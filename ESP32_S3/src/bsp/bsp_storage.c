/**
  ******************************************************************************
  * @file    bsp_storage.c
  * @brief   非易失存储实现（NVS + SPIFFS）
  *
  *  分区布局见工程根目录 partitions.csv：
  *     nvs      24KB    -> 键值对（标定值、设置）
  *     factory   3MB    -> 应用
  *     storage  ~13MB   -> 资产文件（字库、动画、动作库）
  *
  *  设计取舍：
  *    1. KV 和资产分开，因为 NVS 适合"小、频繁、要原子"，SPIFFS 适合"大、按文件"
  *    2. 版本化 KV 用 [magic][len][payload] 打包成一个 blob，避免结构体改版后
  *       旧数据被当成新结构体解析（那种 bug 不报错、极难查）
  *    3. 资产文件名做白名单校验，防止 ".." 跳出挂载点
  *    4. 首次挂载失败会尝试格式化一次 —— 新板子/新分区表第一次上电就是空文件系统
  ******************************************************************************
  */

#include "bsp_storage.h"

#include "esp_log.h"
#include "esp_spiffs.h"
#include "nvs.h"
#include "nvs_flash.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static const char *TAG = "storage";

/* NVS 命名空间。沿用之前存零偏/轴向用的那个，老数据不用迁移。 */
#define NVS_NS                  "sword"

/* 资产分区的 label（要和 partitions.csv 里的名字一致）*/
#define BSP_STORAGE_PART_LABEL  "storage"

/* 版本化 blob 的头长度：magic(4) + payload_len(4) */
#define VERSIONED_HDR_LEN       8u

/* 路径缓冲长度 */
#define STORAGE_PATH_MAX        96

static uint8_t      s_kv_ready    = 0;
static uint8_t      s_asset_ready = 0;
static uint8_t      s_init_done   = 0;
static uint32_t     s_boot_count  = 0;
static nvs_handle_t s_nvs         = 0;

/* -------------------------------------------------------------------------- */

static esp_err_t kv_open_rw(void)
{
  if (s_kv_ready != 0u)
  {
    return ESP_OK;
  }
  return ESP_ERR_INVALID_STATE;
}

/* -------------------------------------------------------------------------- */

uint8_t bsp_storage_init(void)
{
  esp_err_t err;

  if (s_init_done != 0u)
  {
    return (s_kv_ready != 0u) ? ((s_asset_ready != 0u) ? BSP_STORAGE_OK
                                                       : BSP_STORAGE_NO_PARTITION)
                              : BSP_STORAGE_ERR;
  }
  s_init_done = 1u;

  /* ---- 1) NVS：小数据 ---- */
  err = nvs_flash_init();
  if ((err == ESP_ERR_NVS_NO_FREE_PAGES) || (err == ESP_ERR_NVS_NEW_VERSION_FOUND))
  {
    /* 分区满 / 版本变了：擦掉重来。只在第一次或改过分区表时发生 */
    ESP_LOGW(TAG, "nvs needs erase (%s), erasing ...", esp_err_to_name(err));
    (void)nvs_flash_erase();
    err = nvs_flash_init();
  }

  if (err == ESP_OK)
  {
    if (nvs_open(NVS_NS, NVS_READWRITE, &s_nvs) == ESP_OK)
    {
      s_kv_ready = 1u;

      /* 启动计数：每条标定记录会带上它，用来判断存下来的数据有多旧 */
      {
        uint32_t n = 0;

        if (nvs_get_u32(s_nvs, "bootcnt", &n) != ESP_OK)
        {
          n = 0;                      /* 第一次上电 */
        }
        n++;
        (void)nvs_set_u32(s_nvs, "bootcnt", n);
        (void)nvs_commit(s_nvs);
        s_boot_count = n;
      }

      ESP_LOGI(TAG, "nvs ready (namespace \"%s\"), this is boot #%u",
               NVS_NS, (unsigned)s_boot_count);
    }
    else
    {
      ESP_LOGE(TAG, "nvs_open failed -- calibration cannot be saved");
    }
  }
  else
  {
    ESP_LOGE(TAG, "nvs_flash_init failed: %s", esp_err_to_name(err));
  }

  /* ---- 2) SPIFFS：资产文件 ---- */
  {
    esp_vfs_spiffs_conf_t conf = {
      .base_path              = BSP_STORAGE_MOUNT_POINT,
      .partition_label        = BSP_STORAGE_PART_LABEL,
      .max_files              = 4,
      .format_if_mount_failed = false,
    };

    err = esp_vfs_spiffs_register(&conf);

    if (err != ESP_OK)
    {
      /* 第一次上电 / 换过分区表时文件系统是空的，格式化一次再挂 */
      ESP_LOGW(TAG, "spiffs mount failed (%s), formatting once ...",
               esp_err_to_name(err));
      (void)esp_spiffs_format(BSP_STORAGE_PART_LABEL);
      err = esp_vfs_spiffs_register(&conf);
    }

    if (err == ESP_OK)
    {
      size_t total = 0;
      size_t used  = 0;

      s_asset_ready = 1u;
      if (esp_spiffs_info(BSP_STORAGE_PART_LABEL, &total, &used) == ESP_OK)
      {
        ESP_LOGI(TAG, "asset partition ready: %u KB total, %u KB used",
                 (unsigned)(total / 1024u), (unsigned)(used / 1024u));
      }
    }
    else
    {
      ESP_LOGW(TAG, "asset partition NOT available (%s) -- fonts/animations "
                    "cannot be stored yet. KV still works.",
               esp_err_to_name(err));
      s_asset_ready = 0u;
    }
  }

  if (s_kv_ready == 0u)
  {
    return BSP_STORAGE_ERR;
  }
  return (s_asset_ready != 0u) ? BSP_STORAGE_OK : BSP_STORAGE_NO_PARTITION;
}

uint8_t bsp_storage_asset_available(void)
{
  return s_asset_ready;
}

/* -------------------------------------------------------------------------- */
/*                             小数据：键值对                                  */
/* -------------------------------------------------------------------------- */

uint8_t bsp_storage_kv_set(const char *key, const void *data, size_t len)
{
  esp_err_t err;

  if ((key == NULL) || (data == NULL))
  {
    return BSP_STORAGE_ERR;
  }
  if (len > BSP_STORAGE_KV_MAX_LEN)
  {
    /* NVS 分区只有 24KB，大块请走资产分区 */
    ESP_LOGW(TAG, "kv_set(\"%s\") len=%u > %u, use the asset partition instead",
             key, (unsigned)len, (unsigned)BSP_STORAGE_KV_MAX_LEN);
    return BSP_STORAGE_TOO_LARGE;
  }
  if (kv_open_rw() != ESP_OK)
  {
    return BSP_STORAGE_ERR;
  }

  err = nvs_set_blob(s_nvs, key, data, len);
  if (err == ESP_OK)
  {
    err = nvs_commit(s_nvs);
  }
  return (err == ESP_OK) ? BSP_STORAGE_OK : BSP_STORAGE_ERR;
}

uint8_t bsp_storage_kv_get(const char *key, void *out, size_t expected_len)
{
  size_t    len = expected_len;
  esp_err_t err;

  if ((key == NULL) || (out == NULL) || (expected_len == 0u))
  {
    return BSP_STORAGE_ERR;
  }
  if (kv_open_rw() != ESP_OK)
  {
    return BSP_STORAGE_ERR;
  }

  err = nvs_get_blob(s_nvs, key, out, &len);
  if (err == ESP_ERR_NVS_NOT_FOUND)
  {
    return BSP_STORAGE_NOT_FOUND;
  }
  if (err == ESP_ERR_NVS_INVALID_LENGTH)
  {
    return BSP_STORAGE_BAD_DATA;    /* 存的和要的长度不一样：结构体改过了 */
  }
  if (err != ESP_OK)
  {
    return BSP_STORAGE_ERR;
  }
  return (len == expected_len) ? BSP_STORAGE_OK : BSP_STORAGE_BAD_DATA;
}

uint8_t bsp_storage_kv_erase(const char *key)
{
  esp_err_t err;

  if ((key == NULL) || (kv_open_rw() != ESP_OK))
  {
    return BSP_STORAGE_ERR;
  }

  err = nvs_erase_key(s_nvs, key);
  if (err == ESP_ERR_NVS_NOT_FOUND)
  {
    return BSP_STORAGE_OK;          /* 本来就没有，算成功 */
  }
  if (err == ESP_OK)
  {
    err = nvs_commit(s_nvs);
  }
  return (err == ESP_OK) ? BSP_STORAGE_OK : BSP_STORAGE_ERR;
}

uint8_t bsp_storage_kv_exists(const char *key)
{
  size_t len = 0;

  if ((key == NULL) || (kv_open_rw() != ESP_OK))
  {
    return 0u;
  }
  return (nvs_get_blob(s_nvs, key, NULL, &len) == ESP_OK) ? 1u : 0u;
}

/* -------------------------------------------------------------------------- */

uint8_t bsp_storage_kv_set_versioned(const char *key, uint32_t magic,
                                     const void *data, size_t len)
{
  uint8_t  *buf;
  uint8_t   rc;
  uint32_t  len32 = (uint32_t)len;

  if ((len == 0u) || (len > BSP_STORAGE_KV_MAX_LEN))
  {
    return BSP_STORAGE_TOO_LARGE;
  }

  /* 用堆而不是栈：2KB 的临时缓冲放在启动任务的栈上有风险 */
  buf = (uint8_t *)malloc(VERSIONED_HDR_LEN + len);
  if (buf == NULL)
  {
    return BSP_STORAGE_ERR;
  }

  memcpy(buf, &magic, 4);
  memcpy(buf + 4, &len32, 4);
  memcpy(buf + VERSIONED_HDR_LEN, data, len);

  rc = bsp_storage_kv_set(key, buf, VERSIONED_HDR_LEN + len);
  free(buf);
  return rc;
}

uint8_t bsp_storage_kv_get_versioned(const char *key, uint32_t magic,
                                     void *out, size_t expected_len)
{
  uint8_t  *buf;
  size_t    blob_len = 0;
  uint8_t   rc;
  uint32_t  magic_in;
  uint32_t  len_in;

  if ((out == NULL) || (expected_len == 0u) || (kv_open_rw() != ESP_OK))
  {
    return BSP_STORAGE_ERR;
  }

  /* 先问一下 blob 多大 */
  if (nvs_get_blob(s_nvs, key, NULL, &blob_len) != ESP_OK)
  {
    return BSP_STORAGE_NOT_FOUND;
  }
  if ((blob_len < VERSIONED_HDR_LEN) || (blob_len > (BSP_STORAGE_KV_MAX_LEN +
                                                    VERSIONED_HDR_LEN)))
  {
    return BSP_STORAGE_BAD_DATA;
  }

  buf = (uint8_t *)malloc(blob_len);
  if (buf == NULL)
  {
    return BSP_STORAGE_ERR;
  }

  rc = bsp_storage_kv_get(key, buf, blob_len);
  if (rc != BSP_STORAGE_OK)
  {
    free(buf);
    return rc;
  }

  memcpy(&magic_in, buf, 4);
  memcpy(&len_in, buf + 4, 4);

  /* magic 对不上 -> 旧版本数据，当作没有 */
  if ((magic_in != magic) || (len_in != (uint32_t)expected_len) ||
      (blob_len != (VERSIONED_HDR_LEN + len_in)))
  {
    free(buf);
    return BSP_STORAGE_BAD_DATA;
  }

  memcpy(out, buf + VERSIONED_HDR_LEN, expected_len);
  free(buf);
  return BSP_STORAGE_OK;
}

/* -------------------------------------------------------------------------- */
/*                            大文件：资产                                    */
/* -------------------------------------------------------------------------- */

/* 文件名白名单：禁止绝对路径、禁止 ".."、禁止反斜杠和控制字符 */
static uint8_t storage_name_ok(const char *name)
{
  const char *p;

  if ((name == NULL) || (*name == '\0') || (*name == '/'))
  {
    return 0u;
  }
  if (strstr(name, "..") != NULL)
  {
    return 0u;
  }

  for (p = name; *p != '\0'; p++)
  {
    unsigned char c = (unsigned char)*p;

    if ((c < 0x20u) || (c == '\\') || (c == ':'))
    {
      return 0u;
    }
  }
  return 1u;
}

static uint8_t storage_build_path(const char *name, char *path, size_t path_len)
{
  int n;

  if (storage_name_ok(name) == 0u)
  {
    return 0u;
  }
  n = snprintf(path, path_len, "%s/%s", BSP_STORAGE_MOUNT_POINT, name);
  if ((n <= 0) || ((size_t)n >= path_len))
  {
    return 0u;                      /* 名字太长，被截断了 */
  }
  return 1u;
}

uint8_t bsp_storage_asset_write(const char *name, const void *data, size_t len)
{
  char   path[STORAGE_PATH_MAX];
  FILE  *f;
  size_t written;

  if (s_asset_ready == 0u)
  {
    return BSP_STORAGE_NO_PARTITION;
  }
  if ((data == NULL) || (storage_build_path(name, path, sizeof(path)) == 0u))
  {
    return BSP_STORAGE_BAD_NAME;
  }

  (void)remove(path);               /* 覆盖写：先删，避免残留尾部 */

  f = fopen(path, "wb");
  if (f == NULL)
  {
    ESP_LOGE(TAG, "fopen(\"%s\", wb) failed", path);
    return BSP_STORAGE_ERR;
  }

  written = fwrite(data, 1, len, f);
  (void)fclose(f);

  if (written != len)
  {
    ESP_LOGE(TAG, "short write on \"%s\": %u/%u", name,
             (unsigned)written, (unsigned)len);
    return BSP_STORAGE_TOO_LARGE;   /* 多半是分区满了 */
  }
  return BSP_STORAGE_OK;
}

uint8_t bsp_storage_asset_read(const char *name, void *out, size_t max_len,
                               size_t *out_len)
{
  char   path[STORAGE_PATH_MAX];
  FILE  *f;
  size_t got;

  if (out_len != NULL)
  {
    *out_len = 0;
  }
  if (s_asset_ready == 0u)
  {
    return BSP_STORAGE_NO_PARTITION;
  }
  if ((out == NULL) || (max_len == 0u) ||
      (storage_build_path(name, path, sizeof(path)) == 0u))
  {
    return BSP_STORAGE_BAD_NAME;
  }

  f = fopen(path, "rb");
  if (f == NULL)
  {
    return BSP_STORAGE_NOT_FOUND;
  }

  got = fread(out, 1, max_len, f);
  (void)fclose(f);

  if (out_len != NULL)
  {
    *out_len = got;
  }

  if (got >= max_len)
  {
    /* 可能还有剩余：让调用方知道缓冲区不够 */
    return BSP_STORAGE_TOO_LARGE;
  }
  return BSP_STORAGE_OK;
}

uint8_t bsp_storage_asset_size(const char *name, size_t *out_size)
{
  char        path[STORAGE_PATH_MAX];
  struct stat st;

  if (out_size == NULL)
  {
    return BSP_STORAGE_ERR;
  }
  *out_size = 0;

  if (s_asset_ready == 0u)
  {
    return BSP_STORAGE_NO_PARTITION;
  }
  if (storage_build_path(name, path, sizeof(path)) == 0u)
  {
    return BSP_STORAGE_BAD_NAME;
  }

  if (stat(path, &st) != 0)
  {
    return BSP_STORAGE_NOT_FOUND;
  }

  *out_size = (size_t)st.st_size;
  return BSP_STORAGE_OK;
}

uint8_t bsp_storage_asset_exists(const char *name)
{
  size_t sz = 0;

  return (bsp_storage_asset_size(name, &sz) == BSP_STORAGE_OK) ? 1u : 0u;
}

uint8_t bsp_storage_asset_erase(const char *name)
{
  char path[STORAGE_PATH_MAX];

  if (s_asset_ready == 0u)
  {
    return BSP_STORAGE_NO_PARTITION;
  }
  if (storage_build_path(name, path, sizeof(path)) == 0u)
  {
    return BSP_STORAGE_BAD_NAME;
  }
  if (remove(path) != 0)
  {
    return BSP_STORAGE_NOT_FOUND;
  }
  return BSP_STORAGE_OK;
}

/* -------------------------------------------------------------------------- */

uint32_t bsp_storage_boot_count(void)
{
  return s_boot_count;
}

/* -------------------------------------------------------------------------- */

void bsp_storage_get_info(bsp_storage_info_t *out)
{
  if (out == NULL)
  {
    return;
  }

  memset(out, 0, sizeof(*out));
  out->kv_ready    = s_kv_ready;
  out->asset_ready = s_asset_ready;

  if (s_kv_ready != 0u)
  {
    nvs_stats_t st;

    if (nvs_get_stats(NULL, &st) == ESP_OK)
    {
      /* 每个 entry 32 字节 */
      out->kv_total_bytes = (uint32_t)st.total_entries * 32u;
      out->kv_used_bytes  = (uint32_t)st.used_entries  * 32u;
    }
  }

  if (s_asset_ready != 0u)
  {
    size_t total = 0;
    size_t used  = 0;

    if (esp_spiffs_info(BSP_STORAGE_PART_LABEL, &total, &used) == ESP_OK)
    {
      out->asset_total_bytes = (uint32_t)total;
      out->asset_used_bytes  = (uint32_t)used;
    }
  }
}

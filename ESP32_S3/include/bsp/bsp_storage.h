/**
  ******************************************************************************
  * @file    bsp_storage.h
  * @brief   非易失存储统一接口 —— 标定值 / 设置 / 字库 / 动画 / 动作库
  *
  * ============================================================================
  * 一、为什么需要这一层
  *
  *   ESP32-S3 **没有片内 EEPROM**。STM32 上那种 `EEPROM_Read/Program` 的
  *   用法在这里不存在。现在可用的非易失存储是 16MB 片外 SPI Flash，
  *   它被切成两部分用：
  *
  *     ① NVS 分区（24KB）   —— 小数据：键值对。标定值、设置、用户参数
  *     ② storage 分区（约13MB）—— 大文件：字库、动画、动作库、音频
  *
  *   这两者物理上都在同一颗 Flash 里，但用法差别很大：
  *   NVS 是「小、频繁改写、要原子性」；SPIFFS 是「大、按文件读写」。
  *   把标定值塞进 SPIFFS 会浪费空间也慢，把几百 KB 的字库塞 NVS 会碎片化。
  *
  * ============================================================================
  * 二、将来画 PCB 加大容量 EEPROM 怎么办
  *
  *   只要实现下面这套函数，换成 I2C/SPI EEPROM 或 FRAM 时**上层一行不用改**：
  *
  *     bsp_storage_kv_set / bsp_storage_kv_get / bsp_storage_kv_erase
  *     bsp_storage_asset_* （EEPROM 装不下大字库，通常只实现 KV 部分）
  *
  *   判断依据很简单：如果目标器件能装下并且掉电不丢，就换实现。
  *   接口语义（返回码、magic 校验、版本化）保持不变即可。
  *
  * ============================================================================
  * 三、现在有什么、还没接什么
  *
  *   已实现并验证：KV（标定值已经在用）、资产文件读写、分区自动格式化。
  *   还没有内容：字库、动画、动作库的实际数据 —— 等 PCB 和素材好了再往里写，
  *   写入方只要调 bsp_storage_asset_write("font/8x16.bin", buf, len) 即可。
  ******************************************************************************
  */

#ifndef __BSP_STORAGE_H
#define __BSP_STORAGE_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stddef.h>
#include <stdint.h>

/* ---------------- 返回码 ---------------- */
#define BSP_STORAGE_OK              0u   /* 成功 */
#define BSP_STORAGE_ERR             1u   /* 一般错误（IO / 打开失败）*/
#define BSP_STORAGE_NOT_FOUND       2u   /* 键或文件不存在 */
#define BSP_STORAGE_NO_PARTITION    3u   /* 资产分区不可用（还没做出来）*/
#define BSP_STORAGE_TOO_LARGE       4u   /* 超出容量上限 */
#define BSP_STORAGE_BAD_DATA        5u   /* magic 或长度对不上（旧版本数据）*/
#define BSP_STORAGE_BAD_NAME        6u   /* 文件名非法 */

/* 资产分区的挂载点。之后所有资产路径都以它开头。 */
#define BSP_STORAGE_MOUNT_POINT     "/storage"

/* KV 单个值的大小上限。超过就说明该用资产分区了。
 * NVS 分区只有 24KB，塞大块会直接失败，这里提前拦住并给出明确返回码。 */
#define BSP_STORAGE_KV_MAX_LEN      2048u

/* ---------------- 生命周期 ---------------- */

/* 初始化 NVS + 尝试挂载资产分区。
 * 返回 BSP_STORAGE_OK          = KV 和资产都能用
 *      BSP_STORAGE_NO_PARTITION = KV 能用，但资产分区还没做（可接受，不阻塞启动）
 *      BSP_STORAGE_ERR          = 连 NVS 都没起来（严重，标定值将无法保存） */
uint8_t bsp_storage_init(void);

/* 资产分区是否可用（1 = 可读写文件）*/
uint8_t bsp_storage_asset_available(void);

/* ---------------- 小数据：键值对（NVS）---------------- */

/* 直接存一段原始数据。key 最长 15 字符（NVS 限制）。
 * 返回 BSP_STORAGE_OK / TOO_LARGE / ERR */
uint8_t bsp_storage_kv_set(const char *key, const void *data, size_t len);

/* 读回。expected_len 必须和写入时一致，否则返回 BAD_DATA。
 * 返回 OK / NOT_FOUND / BAD_DATA / ERR */
uint8_t bsp_storage_kv_get(const char *key, void *out, size_t expected_len);

uint8_t bsp_storage_kv_erase(const char *key);
uint8_t bsp_storage_kv_exists(const char *key);

/* ---- 带 magic 的版本化存取（推荐用法）----
 *
 * 解决的问题：以后结构体字段变了，旧数据还在 Flash 里。
 * 直接按新结构体解析会得到垃圾值 —— 而且不报错，最难查的那种 bug。
 * 这里在数据头上加 4 字节 magic + 4 字节长度，对不上就当没有，用默认值。
 *
 * 改结构体时把 magic 换一个数字，旧数据自动失效，不用手动擦 Flash。 */
uint8_t bsp_storage_kv_set_versioned(const char *key, uint32_t magic,
                                     const void *data, size_t len);
uint8_t bsp_storage_kv_get_versioned(const char *key, uint32_t magic,
                                     void *out, size_t expected_len);

/* ---------------- 大文件：资产（SPIFFS）----------------
 *
 * 用途：字库、二维小人动作库、动画帧、预置音效……
 * 名字可以带子目录，例如 "font/ascii8x16.bin"、"anim/idle.bin"。
 * 非法名字（含 ".."、以 '/' 开头、含控制字符）会被拒绝。
 */

/* 覆盖写入整个文件。len 超过剩余空间返回 TOO_LARGE。 */
uint8_t bsp_storage_asset_write(const char *name, const void *data, size_t len);

/* 读取。out_len 返回实际读到的字节数；max_len 是 out 的容量。
 * 返回 OK / NOT_FOUND / NO_PARTITION / TOO_LARGE / BAD_NAME */
uint8_t bsp_storage_asset_read(const char *name, void *out, size_t max_len,
                               size_t *out_len);

/* 查询文件大小（不读内容）*/
uint8_t bsp_storage_asset_size(const char *name, size_t *out_size);

uint8_t bsp_storage_asset_exists(const char *name);
uint8_t bsp_storage_asset_erase(const char *name);

/* ---------------- 容量信息 ---------------- */
typedef struct
{
  uint8_t  kv_ready;            /* 1 = NVS 可用 */
  uint8_t  asset_ready;         /* 1 = 资产分区可用 */
  uint32_t kv_total_bytes;      /* NVS 分区容量 */
  uint32_t kv_used_bytes;
  uint32_t asset_total_bytes;   /* 资产分区容量 */
  uint32_t asset_used_bytes;
} bsp_storage_info_t;

/* 填一次容量信息，用来在日志里打印或做空间检查 */
void bsp_storage_get_info(bsp_storage_info_t *out);

/* 本次上电是第几次启动（NVS 里维护的累加计数器）。
 *
 * 存在的意义：存下来的标定值不知道是什么时候测的，凭什么信它？
 * 用这个计数器能给每条记录打上「标定于第 N 次上电」的标签，
 * 读回来的时候一减就知道隔了多少次启动、有多旧。
 *
 * 需要在 bsp_storage_init() 之后调用；未初始化返回 0。 */
uint32_t bsp_storage_boot_count(void);

#ifdef __cplusplus
}
#endif

#endif /* __BSP_STORAGE_H */

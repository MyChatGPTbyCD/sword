/**
  ******************************************************************************
  * @file    app_light.h
  * @brief   灯效渲染（纯整型，按「剑身位置」渲染，两侧自动镜像）
  *
  *          本模块只认位置 0..BLADE_POS_NUM-1（0=剑柄，末位=剑尖），
  *          不关心灯带是 U 形还是直线 —— 映射由 bsp_ws2812 负责。
  ******************************************************************************
  */

#ifndef __APP_LIGHT_H
#define __APP_LIGHT_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* 灯效 ID */
#define FX_IDLE    0u     /* 待机呼吸 */
#define FX_THRUST  1u     /* 刺：白爆闪 */
#define FX_CLOUD   2u     /* 云：色块横扫 */
#define FX_LIFT    3u     /* 撩：红->白彗星冲向剑尖 */

void app_light_init(void);

/* 触发一个灯效。dir：云用 ±1 决定横扫方向，其余传 0 即可 */
void app_light_play(uint8_t fx, int8_t dir, uint32_t now_ms);

/* 渲染节拍，内部按 FX_RENDER_PERIOD_MS 限流，可以每轮主循环调一次 */
void app_light_tick(uint32_t now_ms);

/* ---- 调试用 ---- */
extern uint8_t  g_fx_current;
extern int8_t   g_fx_dir;
extern uint16_t g_fx_elapsed_ms;
extern uint32_t g_fx_commit_drop;   /* 因上一帧未发完而丢掉的帧数 */

#ifdef __cplusplus
}
#endif

#endif /* __APP_LIGHT_H */

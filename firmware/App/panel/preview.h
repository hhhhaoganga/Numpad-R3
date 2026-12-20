#pragma once
#include <stdint.h>
// 同一个工作线程串行调用；输出缓冲区需容纳 240×320 个 ARGB 像素。
int Panel_RenderSnapshot(const uint8_t *data, int length, uint32_t *pixels);
void Panel_PushLocalSample(const uint8_t *sample, int reset);

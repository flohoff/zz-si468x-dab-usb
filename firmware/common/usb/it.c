/* SPDX-License-Identifier: CC0-1.0 */
#include "board.h"

extern PCD_HandleTypeDef hpcd;

void NMI_Handler(void) {}
void HardFault_Handler(void) { NVIC_SystemReset(); }
void MemManage_Handler(void) { NVIC_SystemReset(); }
void BusFault_Handler(void) { NVIC_SystemReset(); }
void UsageFault_Handler(void) { NVIC_SystemReset(); }
void SVC_Handler(void) {}
void DebugMon_Handler(void) {}
void PendSV_Handler(void) {}
void SysTick_Handler(void) { HAL_IncTick(); }
void USB_IRQHandler(void) { HAL_PCD_IRQHandler(&hpcd); }

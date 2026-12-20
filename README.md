# EXTI MCAL Module

The **EXTI (External Interrupt) MCAL module** provides an abstraction layer for managing external interrupt lines on STM32 microcontrollers.  
This module is part of the MCAL layer and ensures a unified API across different STM32 families.  
Different families are maintained in separate branches; users can switch to the appropriate branch for their MCU family.

---

## Features

- Initialization and deinitialization of EXTI peripheral
- Task handler for periodic servicing
- Support for default configuration retrieval
- Standardized request state return values
- Versioning support for module management

---

## Public API

### Module Information

- `exti_ModuleVersion_t Exti_Get_ModuleVersion ( void );`  
  Returns the current version of the EXTI module.

---

### Initialization

- `exti_RequestState_t Exti_Init ( exti_PeriphConfig_t * const extiConfig );`  
  Initializes the EXTI peripheral with the provided configuration.

- `exti_RequestState_t Exti_Deinit ( exti_PeriphConfig_t * const extiConfig );`  
  Deinitializes the EXTI peripheral and resets the configuration.

- `void Exti_Task ( void );`  
  Handles EXTI-related periodic tasks (if required by the implementation).

- `exti_RequestState_t Exti_Get_DefaultConfig ( exti_PeriphConfig_t * const extiConfig );`  
  Retrieves a default configuration structure for EXTI initialization.

### Peripheral event lines

- `exti_RequestState_t Exti_Set_LineActive ( exti_LineId_t lineId, const exti_LineConfig_t * const lineConfig );`  
  Enables a peripheral event line as wake-up with interrupt, event or both (configurable line: trigger edge(s),
  direct line: `EXTI_TRIGGER_EDGE_NONE`).
- `exti_RequestState_t Exti_Set_LineInactive ( exti_LineId_t lineId );`  
  Masks the line and clears the triggers of a configurable line.
- `exti_RequestState_t Exti_Set_LinePendingClear ( exti_LineId_t lineId );`  
  Clears the pending flag of a configurable line.
- `exti_RequestState_t Exti_Get_LineType ( exti_LineId_t lineId, exti_LineType_t * const lineType );`  
  Reports whether the line is configurable or direct.
- `exti_RequestState_t Exti_Get_LinePending ( exti_LineId_t lineId, exti_TriggerEdge_t * const pendingEdge );`  
  Reads the pending state of a configurable line (the configured edge(s) when pending, `EXTI_TRIGGER_EDGE_NONE`
  otherwise - STM32H7 has one pending flag per line for both edges).

STM32H7 lines (`exti_LineId_t`, the lines used by the Mcal modules of the family): PVD / AVD (16), RTC alarms (17),
RTC tamper / timestamp / LSE CSS (18), RTC wakeup (19), COMP1 (20), COMP2 (21), LPTIM1 .. LPTIM5 wakeup (47, 48, 50,
52, 53), LPTIM2 / LPTIM3 output (49, 51), HDMI-CEC wakeup (85, 54 on STM32H7R / H7S), DTS wakeup (88, 77 on
STM32H7R / H7S); every item exists only where the peripheral exists. The masks and the pending flag are those of
the core the code runs on: CPU1 registers on the Cortex-M7 and the single-core lines, CPU2 registers (C2IMR / C2EMR
/ C2PR) on the Cortex-M4 of the dual-core lines (CMSIS `CORE_CM4`); the trigger registers are common for both cores.
The D3 domain pending mask (D3PMR / D3PCR, wake-up of the D3 domain alone) is not part of this version. The other
event inputs of the device (wake-up of the USART / I2C / SPI ..., interrupts of the D3 peripherals) are not in the
list yet.

---

## Usage Notes

- The EXTI module is hardware dependent and must be configured per STM32 family branch.  
- The **default configuration API** helps to ensure safe initialization.  
- The `Task` function should be periodically called if asynchronous handling or background processing is implemented.  
- STM32H7: the GPIO port of the line is selected in SYSCFG EXTICR, lines 5 - 9 share NVIC vector EXTI9_5 and
  lines 10 - 15 share EXTI15_10 (priority of the last initialized line of the group).  
- STM32H7R / H7S (Ral family STM32H7RS): the port is selected in SBS EXTICR (SBS clock), every line 0 - 15 has its
  own NVIC vector EXTI0 - EXTI15, ports A - H and M - P.  

---

# 🛠 CMake Integration

```cmake
target_link_libraries(User_Lib PRIVATE Exti_Lib)
```

---

## License

This project is licensed under the **Creative Commons Attribution–NonCommercial 4.0 International (CC BY-NC 4.0)**.

You are free to use, modify, and share this work for **non-commercial purposes**, provided appropriate credit is given.

See [LICENSE.md](LICENSE.md) for full terms or visit [creativecommons.org/licenses/by-nc/4.0](https://creativecommons.org/licenses/by-nc/4.0/).

---

## Authors

- **Mr.Nobody** — [embedbits.com](https://embedbits.com)

Contributions are welcome! Please open a pull request.

---

## 🌐 Useful Links

- [STM32CubeIDE](https://www.st.com/en/development-tools/stm32cubeide.html)
- [Azure DevOps](https://azure.microsoft.com/en-us/services/devops/)
- [Embedbits Github](https://github.com/Embedbits)
- [CC BY-NC 4.0 License](https://creativecommons.org/licenses/by-nc/4.0/)
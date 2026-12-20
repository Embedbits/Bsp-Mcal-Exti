/**
 * \defgroup Exti Exti
 * \brief Exti module
 */

/**
 * \author Mr.Nobody
 * \file Exti_Types.h
 * \ingroup Exti
 * \brief Exti module global types definition
 *
 * This file contains the types definitions used across the module and are
 * available for other modules through Port file.
 *
 */

#ifndef EXTI_EXTI_TYPES_H
#define EXTI_EXTI_TYPES_H
/* ============================== INCLUDES ================================== */
#include "stdint.h"                         /* Module types definition        */
#include "Stm32.h"                          /* STM32 Registers definitions    */
/* ========================== SYMBOLIC CONSTANTS ============================ */

/** Null pointer definition */
#define EXTI_NULL_PTR                        ( ( void* ) 0u )

/* ========================== EXPORTED MACROS =============================== */

/* ============================== TYPEDEFS ================================== */

/** \brief Type signaling major version of SW module */
typedef uint8_t exti_MajorVersion_t;


/** \brief Type signaling minor version of SW module */
typedef uint8_t exti_MinorVersion_t;


/** \brief Type signaling patch version of SW module */
typedef uint8_t exti_PatchVersion_t;


/** \brief Type signaling actual version of SW module */
typedef struct
{
    exti_MajorVersion_t Major; /**< Major version */
    exti_MinorVersion_t Minor; /**< Minor version */
    exti_PatchVersion_t Patch; /**< Patch version */
}   exti_ModuleVersion_t;


/** Function status enumeration */
typedef enum
{
    EXTI_FUNCTION_INACTIVE = 0u, /**< Function status is inactive */
    EXTI_FUNCTION_ACTIVE         /**< Function status is active   */
}   exti_FunctionState_t;


/** Enumeration used to signal request processing state */
typedef enum
{
    EXTI_REQUEST_ERROR = 0u, /**< Processing request failed  */
    EXTI_REQUEST_OK          /**< Processing request succeed */
}   exti_RequestState_t;


/** Flag states enumeration */
typedef enum
{
    EXTI_FLAG_INACTIVE = 0u, /**< Inactive flag state */
    EXTI_FLAG_ACTIVE         /**< Active flag state   */
}   exti_FlagState_t;


/** GPIO Pins identification enumeration */
typedef enum
{
    EXTI_PIN_0  , /**< GPIO Pin 0  */
    EXTI_PIN_1  , /**< GPIO Pin 1  */
    EXTI_PIN_2  , /**< GPIO Pin 2  */
    EXTI_PIN_3  , /**< GPIO Pin 3  */
    EXTI_PIN_4  , /**< GPIO Pin 4  */
    EXTI_PIN_5  , /**< GPIO Pin 5  */
    EXTI_PIN_6  , /**< GPIO Pin 6  */
    EXTI_PIN_7  , /**< GPIO Pin 7  */
    EXTI_PIN_8  , /**< GPIO Pin 8  */
    EXTI_PIN_9  , /**< GPIO Pin 9  */
    EXTI_PIN_10 , /**< GPIO Pin 10 */
    EXTI_PIN_11 , /**< GPIO Pin 11 */
    EXTI_PIN_12 , /**< GPIO Pin 12 */
    EXTI_PIN_13 , /**< GPIO Pin 13 */
    EXTI_PIN_14 , /**< GPIO Pin 14 */
    EXTI_PIN_15 , /**< GPIO Pin 15 */
    EXTI_PIN_CNT,
}   exti_PinId_t;


/** GPIO peripheral identification enumeration */
typedef enum
{
#if defined(GPIOA)
    EXTI_PORT_A = 0u, /**< GPIO Port A */
#endif
#if defined(GPIOB)
    EXTI_PORT_B,      /**< GPIO Port B */
#endif
#if defined(GPIOC)
    EXTI_PORT_C,      /**< GPIO Port C */
#endif
#if defined(GPIOD)
    EXTI_PORT_D,      /**< GPIO Port D */
#endif
#if defined(GPIOE)
    EXTI_PORT_E,      /**< GPIO Port E */
#endif
#if defined(GPIOF)
    EXTI_PORT_F,      /**< GPIO Port F */
#endif
#if defined(GPIOG)
    EXTI_PORT_G,      /**< GPIO Port G */
#endif
#if defined(GPIOH)
    EXTI_PORT_H,      /**< GPIO Port H */
#endif
#if defined(GPIOI)
    EXTI_PORT_I,      /**< GPIO Port I */
#endif
#if defined(GPIOJ)
    EXTI_PORT_J,      /**< GPIO Port J */
#endif
#if defined(GPIOK)
    EXTI_PORT_K,      /**< GPIO Port K */
#endif
#if defined(GPIOM)
    EXTI_PORT_M,      /**< GPIO Port M (STM32H7R / H7S) */
#endif
#if defined(GPION)
    EXTI_PORT_N,      /**< GPIO Port N (STM32H7R / H7S) */
#endif
#if defined(GPIOO)
    EXTI_PORT_O,      /**< GPIO Port O (STM32H7R / H7S) */
#endif
#if defined(GPIOP)
    EXTI_PORT_P,      /**< GPIO Port P (STM32H7R / H7S) */
#endif
    EXTI_PORT_CNT
}   exti_PortId_t;


/** Enumeration used to signal pull-up, pull-down or no pull for pin */
typedef enum
{
    EXTI_PIN_PULL_NONE = 0u, /**< No pull up/down is applied/ */
    EXTI_PIN_PULL_UP,        /**< Pull up resistor is used    */
    EXTI_PIN_PULL_DOWN,      /**< Pull down resistor is used  */
}   exti_PinPullCfg_t;


/** Speed of the pin (input pin - affects only slew rate of a later output use) */
typedef enum
{
    EXTI_PIN_SPEED_LOW = 0u , /**< Select I/O low output speed    */
    EXTI_PIN_SPEED_MEDIUM   , /**< Select I/O medium output speed */
    EXTI_PIN_SPEED_HIGH     , /**< Select I/O fast output speed   */
    EXTI_PIN_SPEED_VERY_HIGH, /**< Select I/O high output speed   */
}   exti_PinSpeed_t;


/**
 * \brief Trigger edge of an EXTI line.
 *
 * GPIO lines (\ref exti_PeriphConfig_t) and configurable peripheral event lines
 * (\ref exti_LineConfig_t) require one of the edge items. \ref EXTI_TRIGGER_EDGE_NONE
 * is required by direct peripheral event lines (they have no trigger configuration),
 * is rejected by \ref Exti_Init and by configurable lines and is reported by
 * \ref Exti_Get_LinePending when the line is not pending.
 */
typedef enum
{
    EXTI_TRIGGER_EDGE_FALLING = 0u, /**< Falling edge                                */
    EXTI_TRIGGER_EDGE_RAISING,      /**< Rising edge                                 */
    EXTI_TRIGGER_EDGE_BOTH,         /**< Rising and falling edge                     */
    EXTI_TRIGGER_EDGE_NONE          /**< No trigger edge (direct lines, not pending) */
}   exti_TriggerEdge_t;


/**
 * \brief User ISR callback type definition.
 *
 * Callback receives the detected edge - \ref EXTI_TRIGGER_EDGE_FALLING or
 * \ref EXTI_TRIGGER_EDGE_RAISING.
 *
 * \note STM32H7 EXTI has one pending flag for both edges. With
 *       \ref EXTI_TRIGGER_EDGE_BOTH the edge is derived from the pin level read
 *       in the ISR (high - rising, low - falling).
 */
typedef void ( exti_ExtiIsrCallback_t )( exti_TriggerEdge_t );


/** Interrupt priority of the EXTI line */
typedef uint32_t exti_IrqPrio_t;


/** External interrupt line configuration */
typedef struct
{
    exti_PinId_t            ExtiPin;         /**< Pin number (EXTI line)              */
    exti_PortId_t           ExtiPort;        /**< GPIO port connected to the line     */
    exti_PinPullCfg_t       ExtiPinPull;     /**< Pull resistor of the pin            */
    exti_PinSpeed_t         ExtiPinSpeed;    /**< Speed of the pin                    */
    exti_IrqPrio_t          ExtiPriority;    /**< NVIC priority of the line IRQ       */
    exti_TriggerEdge_t      ExtiTriggerEdge; /**< Trigger edge(s)                     */
    exti_ExtiIsrCallback_t *ExtiCallback;    /**< User callback, can be EXTI_NULL_PTR */
}   exti_PeriphConfig_t;


/**
 * \brief Peripheral event lines (EXTI lines 16 .. 88) named by the connected peripheral.
 *
 * The list holds the lines used by the Mcal modules of the family, present on the
 * device line only: every item is guarded by its peripheral (CMSIS instance macro).
 * The line numbers differ between STM32H7 and STM32H7R / STM32H7S (see the items).
 * Sources: RM0433 Rev 9 Table 150, RM0399 EXTI event input mapping, RM0468 Rev 3
 * Table 143, RM0455 Table 128, RM0477 Table 144. The line type (configurable / direct)
 * is reported by \ref Exti_Get_LineType. The NVIC vector of a peripheral line belongs
 * to the module of the peripheral. The masks and the pending flag are those of the
 * core the code runs on (CPU2 registers on the Cortex-M4 of the dual-core lines).
 */
typedef enum
{
    EXTI_LINE_PVD_AVD = 0u,     /**< Line 16: PVD / AVD output (configurable)                         */
    EXTI_LINE_RTC_ALARM,        /**< Line 17: RTC alarms (configurable)                               */
    EXTI_LINE_RTC_TAMP,         /**< Line 18: RTC tamper, RTC timestamp, LSE CSS (configurable)       */
    EXTI_LINE_RTC_WKUP,         /**< Line 19: RTC wakeup timer (configurable)                         */
#if defined(COMP1)
    EXTI_LINE_COMP1,            /**< Line 20: COMP1 output (configurable)                             */
#endif
#if defined(COMP2)
    EXTI_LINE_COMP2,            /**< Line 21: COMP2 output (configurable)                             */
#endif
#if defined(LPTIM1)
    EXTI_LINE_LPTIM1,           /**< Line 47: LPTIM1 wakeup (direct)                                  */
#endif
#if defined(LPTIM2)
    EXTI_LINE_LPTIM2,           /**< Line 48: LPTIM2 wakeup (direct)                                  */
    EXTI_LINE_LPTIM2_CH1,       /**< Line 49: LPTIM2 output / channel 1 (configurable)                */
#endif
#if defined(LPTIM3)
    EXTI_LINE_LPTIM3,           /**< Line 50: LPTIM3 wakeup (direct)                                  */
    EXTI_LINE_LPTIM3_CH1,       /**< Line 51: LPTIM3 output / channel 1 (configurable)                */
#endif
#if defined(LPTIM4)
    EXTI_LINE_LPTIM4,           /**< Line 52: LPTIM4 wakeup (direct)                                  */
#endif
#if defined(LPTIM5)
    EXTI_LINE_LPTIM5,           /**< Line 53: LPTIM5 wakeup (direct)                                  */
#endif
#if defined(CEC)
    EXTI_LINE_CEC_WKUP,         /**< Line 85 (line 54 on STM32H7R / H7S): HDMI-CEC wakeup (configurable) */
#endif
#if defined(DTS)
    EXTI_LINE_DTS_WKUP,         /**< Line 88 (line 77 on STM32H7R / H7S): DTS wakeup (direct)         */
#endif
    EXTI_LINE_CNT               /**< Count of the peripheral event lines of the device line           */
}   exti_LineId_t;


/** Type of a peripheral event line */
typedef enum
{
    EXTI_LINE_TYPE_CONFIGURABLE = 0u, /**< Edge triggers and pending flag in the EXTI (RTSR / FTSR / PR)        */
    EXTI_LINE_TYPE_DIRECT             /**< No trigger and no pending flag in the EXTI (status in the peripheral) */
}   exti_LineType_t;


/** Mode of an active peripheral event line */
typedef enum
{
    EXTI_LINE_MODE_INTERRUPT = 0u, /**< Wake-up with interrupt (IMR)     */
    EXTI_LINE_MODE_EVENT,          /**< Wake-up with event (EMR)         */
    EXTI_LINE_MODE_BOTH            /**< Wake-up with interrupt and event */
}   exti_LineMode_t;


/** \brief Configuration structure of a peripheral event line (\ref Exti_Set_LineActive) */
typedef struct
{
    exti_LineMode_t    LineMode;    /**< Interrupt, event or both                                            */
    exti_TriggerEdge_t TriggerEdge; /**< Edge(s) of a configurable line, \ref EXTI_TRIGGER_EDGE_NONE for a
                                         direct line                                                        */
}   exti_LineConfig_t;

/* ========================== EXPORTED VARIABLES ============================ */

/* ========================= EXPORTED FUNCTIONS ============================= */


#endif /* EXTI_EXTI_TYPES_H */

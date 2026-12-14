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
#include "Stm32.h"                          /* GPIO utilities functionality   */
#include "Stm32_system.h"
#include "Stm32_exti.h"                     /* MCU EXTI RAL functionality     */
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


/** Flag states enumeration */
typedef enum
{
    EXTI_FLAG_INACTIVE = 0u, /**< Inactive flag state */
    EXTI_FLAG_ACTIVE         /**< Active flag state   */
}   exti_FlagState_t;


/** Enumeration used to signal request processing state */
typedef enum
{
    EXTI_REQUEST_ERROR = 0u, /**< Processing request failed  */
    EXTI_REQUEST_OK          /**< Processing request succeed */
}   exti_RequestState_t;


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
    EXTI_PORT_CNT
}   exti_PortId_t;


/** Enumeration used to signal pull-up, pull-down or no pull for pin */
typedef enum
{
    EXTI_PIN_PULL_NONE = 0u, /**< No pull up/down is applied/ */
    EXTI_PIN_PULL_UP,        /**< Pull up resistor is used    */
    EXTI_PIN_PULL_DOWN,      /**< Pull down resistor is used  */
}   exti_PinPullCfg_t;


/** Enumeration used to select the GPIO pin speed of the EXTI input pin */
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
 * \ref Exti_Get_LinePending when no edge is pending.
 */
typedef enum
{
    EXTI_TRIGGER_EDGE_FALLING = 0u, /**< Falling edge triggers the line            */
    EXTI_TRIGGER_EDGE_RAISING,      /**< Rising edge triggers the line             */
    EXTI_TRIGGER_EDGE_BOTH,         /**< Both edges trigger the line               */
    EXTI_TRIGGER_EDGE_NONE          /**< No trigger edge (direct lines, no pending) */
}   exti_TriggerEdge_t;


/** \brief Error ISR routine type definition */
typedef void ( exti_ExtiIsrCallback_t )( exti_TriggerEdge_t );


/** \brief Interrupt priority of the EXTI line (passed to the NVIC module) */
typedef uint32_t exti_IrqPrio_t;


/** \brief Configuration structure of an EXTI line connected to a GPIO pin (lines 0 .. 15) */
typedef struct
{
    exti_PinId_t            ExtiPin;         /**< GPIO pin number (EXTI line 0 .. 15)      */
    exti_PortId_t           ExtiPort;        /**< GPIO port connected to the line          */
    exti_PinPullCfg_t       ExtiPinPull;     /**< Pull resistor of the pin                 */
    exti_PinSpeed_t         ExtiPinSpeed;    /**< Speed of the pin                         */
    exti_IrqPrio_t          ExtiPriority;    /**< Interrupt priority of the line           */
    exti_TriggerEdge_t      ExtiTriggerEdge; /**< Trigger edge(s) of the line              */
    exti_ExtiIsrCallback_t *ExtiCallback;    /**< Callback called from the ISR, can be EXTI_NULL_PTR */
}   exti_PeriphConfig_t;


/**
 * \brief Peripheral event lines (EXTI lines 16 .. 36) named by the connected peripheral.
 *
 * The list holds only the lines present on the device line: every item is guarded
 * by the CMSIS bit definition of its interrupt mask (EXTI_IMR1_IMxx, EXTI_IMR2_IMxx)
 * as the LL driver does. Lines 34 and 36 exist on STM32C071 only, the other lines
 * listed in RM0490 Rev 6 Table 60 (16 .. 18, 20 .. 22, 24, 26 .. 30, 32, 33, 35)
 * are reserved.
 * The line type (configurable / direct) is reported by \ref Exti_Get_LineType.
 * The NVIC vector of a peripheral line belongs to the module of the peripheral.
 */
typedef enum
{
    EXTI_LINE_RTC = 0u,         /**< Line 19: RTC (direct)                                         */
    EXTI_LINE_I2C1_WKUP,        /**< Line 23: I2C1 wake-up (direct)                                */
    EXTI_LINE_USART1_WKUP,      /**< Line 25: USART1 wake-up (direct)                              */
    EXTI_LINE_LSE_CSS,          /**< Line 31: LSE clock security system (direct)                   */
#if defined(EXTI_IMR2_IM34)
    EXTI_LINE_VDDIO2_VM,        /**< Line 34: VDDIO2 voltage monitor (configurable) - STM32C071    */
#endif
#if defined(EXTI_IMR2_IM36)
    EXTI_LINE_USB_WKUP,         /**< Line 36: USB wake-up (direct) - STM32C071                     */
#endif
    EXTI_LINE_CNT               /**< Count of the peripheral event lines of the device line        */
}   exti_LineId_t;


/** Type of a peripheral event line */
typedef enum
{
    EXTI_LINE_TYPE_CONFIGURABLE = 0u, /**< Edge triggers and pending flags in the EXTI (RTSR / FTSR / RPR / FPR) */
    EXTI_LINE_TYPE_DIRECT             /**< No trigger and no pending flag in the EXTI (status in the peripheral) */
}   exti_LineType_t;


/** Mode of an active peripheral event line */
typedef enum
{
    EXTI_LINE_MODE_INTERRUPT = 0u, /**< Wake-up with interrupt (IMR)            */
    EXTI_LINE_MODE_EVENT,          /**< Wake-up with event (EMR)                */
    EXTI_LINE_MODE_BOTH            /**< Wake-up with interrupt and event        */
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

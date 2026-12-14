/**
 * \author Mr.Nobody
 * \file Exti.c
 * \ingroup Exti
 * \brief External Interrupt module common functionality
 *
 * GPIO lines 0 .. 15 (\ref Exti_Init, \ref Exti_Deinit) and peripheral event
 * lines 19 .. 36 (\ref Exti_Set_LineActive, \ref Exti_Set_LineInactive,
 * \ref Exti_Get_LineType, \ref Exti_Get_LinePending,
 * \ref Exti_Set_LinePendingClear) of the STM32C0 EXTI block.
 *
 * STM32C0 EXTI specifics (RM0490 Rev 6 chapter 14):
 *  - GPIO port of the line is selected in EXTI EXTICR (no SYSCFG, no clock).
 *  - Separate rising (RPR) and falling (FPR) pending registers.
 *  - Lines 0 - 1 share NVIC vector EXTI0_1, lines 2 - 3 share EXTI2_3 and
 *    lines 4 - 15 share EXTI4_15. Priority of the shared vector is the
 *    priority of the last initialized line of the group.
 *  - Register group 32 .. 63 (lines 34 and 36) exists on STM32C071 only.
 *
 */
/* ============================== INCLUDES ================================== */
#include "Exti.h"                           /* Self include                   */
#include "Exti_Port.h"                      /* Own port file include          */
#include "Exti_Types.h"                     /* Module types definitions       */

#include "Nvic_Port.h"                      /* NVIC handler functionality     */
#include "Gpio_Port.h"                      /* GPIO handler functionality     */
#include "Stm32.h"                          /* MCU common functionality       */
#include "Stm32_exti.h"                     /* EXTI module functionality      */
#include "Stm32_utils.h"                    /* MCU utilities functionality    */
#include <stddef.h>                         /* Table sizes (size_t)           */
/* ============================== TYPEDEFS ================================== */

/** \brief Available peripherals configuration structure. */
typedef struct
{
    gpio_PinId_t         GpioPinId;
    nvic_PeriphIrqList_t NvicIrqId;
    nvic_IsrCallback_t   NvicIsr;
    uint32_t             SysLine;
    uint32_t             ExtiLine;
    uint32_t             IrqLinesMask;
}   exti_LinesConfigStruct_t;


typedef struct
{
    exti_PortId_t ExtiPortId;
    gpio_PortId_t GpioPortId;
    uint32_t      SysPortReg;
}   exti_PortConfigStruct_t;


typedef struct
{
    exti_PinId_t            ExtiPinId;
    exti_ExtiIsrCallback_t *ExtiIsrCallback;
}   exti_IsrCallback_t;


/** \brief Register group of a peripheral event line (register set of the EXTI block) */
typedef enum
{
    EXTI_LINE_REG_GROUP_0_31 = 0u, /**< Lines 0 .. 31: IMR1, EMR1, RTSR1, FTSR1, RPR1, FPR1   */
    EXTI_LINE_REG_GROUP_32_63      /**< Lines 32 .. 63: IMR2, EMR2, RTSR2, FTSR2, RPR2, FPR2
                                        (STM32C071 only)                                       */
}   exti_LineRegGroup_t;


/** \brief Peripheral event line description (one row of the line table) */
typedef struct
{
    exti_LineId_t       LineId;   /**< Line identification (equal to the row index)        */
    uint32_t            LineMask; /**< Bit mask of the line in the registers of the group  */
    exti_LineRegGroup_t RegGroup; /**< Register group of the line                          */
    exti_LineType_t     LineType; /**< Configurable or direct line                         */
}   exti_LineConfStruct_t;

/* ======================== FORWARD DECLARATIONS ============================ */

static inline void Exti_IsrHandler( exti_PinId_t lineId );

static const exti_LineConfStruct_t * Exti_Get_LineConf        ( exti_LineId_t lineId );
static void                          Exti_Line_Set_Masks      ( const exti_LineConfStruct_t * const lineConf,
                                                                exti_FunctionState_t itState,
                                                                exti_FunctionState_t eventState );
static void                          Exti_Line_Set_Triggers   ( const exti_LineConfStruct_t * const lineConf,
                                                                exti_TriggerEdge_t triggerEdge );
static void                          Exti_Line_Set_PendingClear( const exti_LineConfStruct_t * const lineConf );
static exti_TriggerEdge_t            Exti_Line_Get_Pending    ( const exti_LineConfStruct_t * const lineConf );

static void Exti_Line0_1_IsrHandler( void );
static void Exti_Line2_3_IsrHandler( void );
static void Exti_Line4_15_IsrHandler( void );

/* ========================== SYMBOLIC CONSTANTS ============================ */

/** Value of major version of SW module */
#define EXTI_MAJOR_VERSION           ( 1u )

/** Value of minor version of SW module */
#define EXTI_MINOR_VERSION           ( 1u )

/** Value of patch version of SW module */
#define EXTI_PATCH_VERSION           ( 0u )

/** Default interrupt priority used by \ref Exti_Get_DefaultConfig (lowest of the 2 priority bits) */
#define EXTI_DEFAULT_IRQ_PRIO        ( 3u )

/** Maximum wait extie for configuration request confirmation */
#define EXTI_EXTIEOUT_RAW               ( 0x84FCB )

/** Lines sharing NVIC vector EXTI0_1 */
#define EXTI_IRQ_LINES_0_1           ( LL_EXTI_LINE_0  | LL_EXTI_LINE_1 )

/** Lines sharing NVIC vector EXTI2_3 */
#define EXTI_IRQ_LINES_2_3           ( LL_EXTI_LINE_2  | LL_EXTI_LINE_3 )

/** Lines sharing NVIC vector EXTI4_15 */
#define EXTI_IRQ_LINES_4_15          ( LL_EXTI_LINE_4  | LL_EXTI_LINE_5  | LL_EXTI_LINE_6  | \
                                       LL_EXTI_LINE_7  | LL_EXTI_LINE_8  | LL_EXTI_LINE_9  | \
                                       LL_EXTI_LINE_10 | LL_EXTI_LINE_11 | LL_EXTI_LINE_12 | \
                                       LL_EXTI_LINE_13 | LL_EXTI_LINE_14 | LL_EXTI_LINE_15   )

/* =============================== MACROS =================================== */

/* ========================== EXPORTED VARIABLES ============================ */

/* =========================== LOCAL VARIABLES ============================== */

static volatile exti_IsrCallback_t              exti_UserCallback[] =
{
  { .ExtiPinId = EXTI_PIN_0  , .ExtiIsrCallback = EXTI_NULL_PTR },
  { .ExtiPinId = EXTI_PIN_1  , .ExtiIsrCallback = EXTI_NULL_PTR },
  { .ExtiPinId = EXTI_PIN_2  , .ExtiIsrCallback = EXTI_NULL_PTR },
  { .ExtiPinId = EXTI_PIN_3  , .ExtiIsrCallback = EXTI_NULL_PTR },
  { .ExtiPinId = EXTI_PIN_4  , .ExtiIsrCallback = EXTI_NULL_PTR },
  { .ExtiPinId = EXTI_PIN_5  , .ExtiIsrCallback = EXTI_NULL_PTR },
  { .ExtiPinId = EXTI_PIN_6  , .ExtiIsrCallback = EXTI_NULL_PTR },
  { .ExtiPinId = EXTI_PIN_7  , .ExtiIsrCallback = EXTI_NULL_PTR },
  { .ExtiPinId = EXTI_PIN_8  , .ExtiIsrCallback = EXTI_NULL_PTR },
  { .ExtiPinId = EXTI_PIN_9  , .ExtiIsrCallback = EXTI_NULL_PTR },
  { .ExtiPinId = EXTI_PIN_10 , .ExtiIsrCallback = EXTI_NULL_PTR },
  { .ExtiPinId = EXTI_PIN_11 , .ExtiIsrCallback = EXTI_NULL_PTR },
  { .ExtiPinId = EXTI_PIN_12 , .ExtiIsrCallback = EXTI_NULL_PTR },
  { .ExtiPinId = EXTI_PIN_13 , .ExtiIsrCallback = EXTI_NULL_PTR },
  { .ExtiPinId = EXTI_PIN_14 , .ExtiIsrCallback = EXTI_NULL_PTR },
  { .ExtiPinId = EXTI_PIN_15 , .ExtiIsrCallback = EXTI_NULL_PTR },
};

_Static_assert( ( ( sizeof( exti_UserCallback ) / sizeof( exti_UserCallback[ 0u ] ) ) == ( (size_t)EXTI_PIN_CNT) ), "User callback table does not match exti_PinId_t" );


/** External interrupt lines configuration array */
static exti_LinesConfigStruct_t const volatile  exti_PinConf[] =
{
  { .GpioPinId = GPIO_PIN_ID_0  , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI0_1  , .ExtiLine = LL_EXTI_LINE_0  , .SysLine = LL_EXTI_CONFIG_LINE0  , .IrqLinesMask = EXTI_IRQ_LINES_0_1  , .NvicIsr = Exti_Line0_1_IsrHandler  },
  { .GpioPinId = GPIO_PIN_ID_1  , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI0_1  , .ExtiLine = LL_EXTI_LINE_1  , .SysLine = LL_EXTI_CONFIG_LINE1  , .IrqLinesMask = EXTI_IRQ_LINES_0_1  , .NvicIsr = Exti_Line0_1_IsrHandler  },
  { .GpioPinId = GPIO_PIN_ID_2  , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI2_3  , .ExtiLine = LL_EXTI_LINE_2  , .SysLine = LL_EXTI_CONFIG_LINE2  , .IrqLinesMask = EXTI_IRQ_LINES_2_3  , .NvicIsr = Exti_Line2_3_IsrHandler  },
  { .GpioPinId = GPIO_PIN_ID_3  , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI2_3  , .ExtiLine = LL_EXTI_LINE_3  , .SysLine = LL_EXTI_CONFIG_LINE3  , .IrqLinesMask = EXTI_IRQ_LINES_2_3  , .NvicIsr = Exti_Line2_3_IsrHandler  },
  { .GpioPinId = GPIO_PIN_ID_4  , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI4_15 , .ExtiLine = LL_EXTI_LINE_4  , .SysLine = LL_EXTI_CONFIG_LINE4  , .IrqLinesMask = EXTI_IRQ_LINES_4_15 , .NvicIsr = Exti_Line4_15_IsrHandler },
  { .GpioPinId = GPIO_PIN_ID_5  , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI4_15 , .ExtiLine = LL_EXTI_LINE_5  , .SysLine = LL_EXTI_CONFIG_LINE5  , .IrqLinesMask = EXTI_IRQ_LINES_4_15 , .NvicIsr = Exti_Line4_15_IsrHandler },
  { .GpioPinId = GPIO_PIN_ID_6  , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI4_15 , .ExtiLine = LL_EXTI_LINE_6  , .SysLine = LL_EXTI_CONFIG_LINE6  , .IrqLinesMask = EXTI_IRQ_LINES_4_15 , .NvicIsr = Exti_Line4_15_IsrHandler },
  { .GpioPinId = GPIO_PIN_ID_7  , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI4_15 , .ExtiLine = LL_EXTI_LINE_7  , .SysLine = LL_EXTI_CONFIG_LINE7  , .IrqLinesMask = EXTI_IRQ_LINES_4_15 , .NvicIsr = Exti_Line4_15_IsrHandler },
  { .GpioPinId = GPIO_PIN_ID_8  , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI4_15 , .ExtiLine = LL_EXTI_LINE_8  , .SysLine = LL_EXTI_CONFIG_LINE8  , .IrqLinesMask = EXTI_IRQ_LINES_4_15 , .NvicIsr = Exti_Line4_15_IsrHandler },
  { .GpioPinId = GPIO_PIN_ID_9  , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI4_15 , .ExtiLine = LL_EXTI_LINE_9  , .SysLine = LL_EXTI_CONFIG_LINE9  , .IrqLinesMask = EXTI_IRQ_LINES_4_15 , .NvicIsr = Exti_Line4_15_IsrHandler },
  { .GpioPinId = GPIO_PIN_ID_10 , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI4_15 , .ExtiLine = LL_EXTI_LINE_10 , .SysLine = LL_EXTI_CONFIG_LINE10 , .IrqLinesMask = EXTI_IRQ_LINES_4_15 , .NvicIsr = Exti_Line4_15_IsrHandler },
  { .GpioPinId = GPIO_PIN_ID_11 , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI4_15 , .ExtiLine = LL_EXTI_LINE_11 , .SysLine = LL_EXTI_CONFIG_LINE11 , .IrqLinesMask = EXTI_IRQ_LINES_4_15 , .NvicIsr = Exti_Line4_15_IsrHandler },
  { .GpioPinId = GPIO_PIN_ID_12 , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI4_15 , .ExtiLine = LL_EXTI_LINE_12 , .SysLine = LL_EXTI_CONFIG_LINE12 , .IrqLinesMask = EXTI_IRQ_LINES_4_15 , .NvicIsr = Exti_Line4_15_IsrHandler },
  { .GpioPinId = GPIO_PIN_ID_13 , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI4_15 , .ExtiLine = LL_EXTI_LINE_13 , .SysLine = LL_EXTI_CONFIG_LINE13 , .IrqLinesMask = EXTI_IRQ_LINES_4_15 , .NvicIsr = Exti_Line4_15_IsrHandler },
  { .GpioPinId = GPIO_PIN_ID_14 , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI4_15 , .ExtiLine = LL_EXTI_LINE_14 , .SysLine = LL_EXTI_CONFIG_LINE14 , .IrqLinesMask = EXTI_IRQ_LINES_4_15 , .NvicIsr = Exti_Line4_15_IsrHandler },
  { .GpioPinId = GPIO_PIN_ID_15 , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI4_15 , .ExtiLine = LL_EXTI_LINE_15 , .SysLine = LL_EXTI_CONFIG_LINE15 , .IrqLinesMask = EXTI_IRQ_LINES_4_15 , .NvicIsr = Exti_Line4_15_IsrHandler },
};

_Static_assert( ( ( sizeof( exti_PinConf ) / sizeof( exti_PinConf[ 0u ] ) ) == ( (size_t)EXTI_PIN_CNT) ), "Peripheral pin lines table does not match exti_PinId_t" );


static exti_PortConfigStruct_t const            exti_PortConf[] =
{
#if defined(GPIOA)
  { .ExtiPortId = EXTI_PORT_A , .GpioPortId = GPIO_PORT_A , .SysPortReg = LL_EXTI_CONFIG_PORTA },
#endif
#if defined(GPIOB)
  { .ExtiPortId = EXTI_PORT_B , .GpioPortId = GPIO_PORT_B , .SysPortReg = LL_EXTI_CONFIG_PORTB },
#endif
#if defined(GPIOC)
  { .ExtiPortId = EXTI_PORT_C , .GpioPortId = GPIO_PORT_C , .SysPortReg = LL_EXTI_CONFIG_PORTC },
#endif
#if defined(GPIOD)
  { .ExtiPortId = EXTI_PORT_D , .GpioPortId = GPIO_PORT_D , .SysPortReg = LL_EXTI_CONFIG_PORTD },
#endif
#if defined(GPIOE)
  { .ExtiPortId = EXTI_PORT_E , .GpioPortId = GPIO_PORT_E , .SysPortReg = LL_EXTI_CONFIG_PORTE },
#endif
#if defined(GPIOF)
  { .ExtiPortId = EXTI_PORT_F , .GpioPortId = GPIO_PORT_F , .SysPortReg = LL_EXTI_CONFIG_PORTF },
#endif
#if defined(GPIOG)
  { .ExtiPortId = EXTI_PORT_G , .GpioPortId = GPIO_PORT_G , .SysPortReg = LL_EXTI_CONFIG_PORTG },
#endif
#if defined(GPIOH)
  { .ExtiPortId = EXTI_PORT_H , .GpioPortId = GPIO_PORT_H , .SysPortReg = LL_EXTI_CONFIG_PORTH },
#endif
#if defined(GPIOI)
  { .ExtiPortId = EXTI_PORT_I , .GpioPortId = GPIO_PORT_I , .SysPortReg = LL_EXTI_CONFIG_PORTI },
#endif
#if defined(GPIOJ)
  { .ExtiPortId = EXTI_PORT_J , .GpioPortId = GPIO_PORT_J , .SysPortReg = LL_EXTI_CONFIG_PORTJ },
#endif
};

_Static_assert( ( ( sizeof( exti_PortConf ) / sizeof( exti_PortConf[ 0u ] ) ) == ( (size_t)EXTI_PORT_CNT) ), "Peripheral port lines table does not match exti_PortId_t" );


/**
 * Peripheral event lines table - the rows follow \ref exti_LineId_t (same guards, same
 * order), the size is checked against EXTI_LINE_CNT at compile time and the row index
 * against the LineId at run time.
 */
static const exti_LineConfStruct_t              exti_LineConf[] =
{
  { .LineId   = EXTI_LINE_RTC             , .LineMask = LL_EXTI_LINE_19 , .RegGroup = EXTI_LINE_REG_GROUP_0_31  , .LineType = EXTI_LINE_TYPE_DIRECT       },
  { .LineId   = EXTI_LINE_I2C1_WKUP       , .LineMask = LL_EXTI_LINE_23 , .RegGroup = EXTI_LINE_REG_GROUP_0_31  , .LineType = EXTI_LINE_TYPE_DIRECT       },
  { .LineId   = EXTI_LINE_USART1_WKUP     , .LineMask = LL_EXTI_LINE_25 , .RegGroup = EXTI_LINE_REG_GROUP_0_31  , .LineType = EXTI_LINE_TYPE_DIRECT       },
  { .LineId   = EXTI_LINE_LSE_CSS         , .LineMask = LL_EXTI_LINE_31 , .RegGroup = EXTI_LINE_REG_GROUP_0_31  , .LineType = EXTI_LINE_TYPE_DIRECT       },
#if defined(EXTI_IMR2_IM34)
  { .LineId   = EXTI_LINE_VDDIO2_VM       , .LineMask = LL_EXTI_LINE_34 , .RegGroup = EXTI_LINE_REG_GROUP_32_63 , .LineType = EXTI_LINE_TYPE_CONFIGURABLE },
#endif
#if defined(EXTI_IMR2_IM36)
  { .LineId   = EXTI_LINE_USB_WKUP        , .LineMask = LL_EXTI_LINE_36 , .RegGroup = EXTI_LINE_REG_GROUP_32_63 , .LineType = EXTI_LINE_TYPE_DIRECT       },
#endif
};

_Static_assert( ( ( sizeof( exti_LineConf ) / sizeof( exti_LineConf[ 0u ] ) ) == ( (size_t)EXTI_LINE_CNT) ), "Peripheral event lines table does not match exti_LineId_t" );

/* ========================= EXPORTED FUNCTIONS ============================= */

/**
 * \brief Returns module SW version
 *
 * \return Module SW version
 */
exti_ModuleVersion_t Exti_Get_ModuleVersion( void )
{
    exti_ModuleVersion_t retVersion;

    retVersion.Major = EXTI_MAJOR_VERSION;
    retVersion.Minor = EXTI_MINOR_VERSION;
    retVersion.Patch = EXTI_PATCH_VERSION;

    return (retVersion);
}


/**
 * \brief Configures external interrupt line
 *
 * Configures the GPIO pin as input, connects it to the EXTI line, configures
 * trigger edges, clears pending flags of the line and enables the line
 * interrupt in EXTI and NVIC. The NVIC vector is shared by a group of lines
 * (EXTI0_1, EXTI2_3, EXTI4_15), its priority is the priority of the last
 * initialized line of the group.
 *
 * \param extiConfig [in]: Pointer to external interrupt configuration structure. Must not be EXTI_NULL_PTR.
 *
 * \return State of request execution. Returns \ref EXTI_REQUEST_OK if request was
 *         success, otherwise returns \ref EXTI_REQUEST_ERROR.
 */
exti_RequestState_t Exti_Init( exti_PeriphConfig_t * const extiConfig )
{
    exti_RequestState_t retState = EXTI_REQUEST_ERROR;

    if( ( EXTI_NULL_PTR            != extiConfig                  ) &&
        ( EXTI_PIN_CNT             >  extiConfig->ExtiPin         ) &&
        ( EXTI_PORT_CNT            >  extiConfig->ExtiPort        ) &&
        ( EXTI_PIN_PULL_DOWN       >= extiConfig->ExtiPinPull     ) &&
        ( EXTI_PIN_SPEED_VERY_HIGH >= extiConfig->ExtiPinSpeed    ) &&
        ( EXTI_TRIGGER_EDGE_BOTH   >= extiConfig->ExtiTriggerEdge )    )
    {
        const exti_PinId_t  pinId            = extiConfig->ExtiPin;
        const uint32_t      extiLine         = exti_PinConf[ pinId ].ExtiLine;
        gpio_RequestState_t gpioRequestState = GPIO_REQUEST_ERROR;
        nvic_RequestState_t nvicReq          = NVIC_REQUEST_ERROR;
        gpio_Config_t       gpioConfig       = { 0u };

        gpioConfig.PortId  = exti_PortConf[ extiConfig->ExtiPort ].GpioPortId;
        gpioConfig.PinId   = exti_PinConf[ pinId ].GpioPinId;
        gpioConfig.PinMode = GPIO_PIN_MODE_INPUT;

        if( EXTI_PIN_PULL_DOWN == extiConfig->ExtiPinPull )
        {
            gpioConfig.PinPull = GPIO_PIN_PULL_DOWN;
        }
        else if( EXTI_PIN_PULL_UP == extiConfig->ExtiPinPull )
        {
            gpioConfig.PinPull = GPIO_PIN_PULL_UP;
        }
        else
        {
            gpioConfig.PinPull = GPIO_PIN_PULL_NONE;
        }

        if( EXTI_PIN_SPEED_LOW == extiConfig->ExtiPinSpeed )
        {
            gpioConfig.PinSpeed = GPIO_PIN_SPEED_LOW;
        }
        else if( EXTI_PIN_SPEED_MEDIUM == extiConfig->ExtiPinSpeed )
        {
            gpioConfig.PinSpeed = GPIO_PIN_SPEED_MEDIUM;
        }
        else if( EXTI_PIN_SPEED_HIGH == extiConfig->ExtiPinSpeed )
        {
            gpioConfig.PinSpeed = GPIO_PIN_SPEED_HIGH;
        }
        else
        {
            gpioConfig.PinSpeed = GPIO_PIN_SPEED_VERY_HIGH;
        }

        /* -1- Configure GPIO pin as input */
        gpioRequestState = Gpio_Init( &gpioConfig );

        if( GPIO_REQUEST_OK == gpioRequestState )
        {
            /* Line interrupt is disabled during configuration */
            LL_EXTI_DisableIT_0_31( extiLine );

            /* Store ISR callback address */
            exti_UserCallback[ pinId ].ExtiIsrCallback = extiConfig->ExtiCallback;

            /* -2- Connect External Line to the GPIO */
            LL_EXTI_SetEXTISource( exti_PortConf[ extiConfig->ExtiPort ].SysPortReg, exti_PinConf[ pinId ].SysLine );

            /* -3- Configure trigger edges */
            LL_EXTI_DisableFallingTrig_0_31( extiLine );
            LL_EXTI_DisableRisingTrig_0_31( extiLine );

            if( ( EXTI_TRIGGER_EDGE_FALLING == extiConfig->ExtiTriggerEdge ) ||
                ( EXTI_TRIGGER_EDGE_BOTH    == extiConfig->ExtiTriggerEdge )    )
            {
                LL_EXTI_EnableFallingTrig_0_31( extiLine );
            }
            else
            {
                /* Falling edge is not used */
            }

            if( ( EXTI_TRIGGER_EDGE_RAISING == extiConfig->ExtiTriggerEdge ) ||
                ( EXTI_TRIGGER_EDGE_BOTH    == extiConfig->ExtiTriggerEdge )    )
            {
                LL_EXTI_EnableRisingTrig_0_31( extiLine );
            }
            else
            {
                /* Rising edge is not used */
            }

            /* -4- Clear pending flags of previous configuration and enable line interrupt */
            LL_EXTI_ClearFallingFlag_0_31( extiLine );
            LL_EXTI_ClearRisingFlag_0_31( extiLine );

            LL_EXTI_EnableIT_0_31( extiLine );

            /* -5- Configure NVIC */
            nvicReq = Nvic_Set_PeriphIrq_Prio( exti_PinConf[ pinId ].NvicIrqId,
                                               (nvic_IrqPrio_t)extiConfig->ExtiPriority );
        }
        else
        {
            /* GPIO configuration failed */
            nvicReq = NVIC_REQUEST_ERROR;
        }

        if( NVIC_REQUEST_OK == nvicReq )
        {
            nvicReq = Nvic_Set_PeriphIrq_Handler( exti_PinConf[ pinId ].NvicIrqId, exti_PinConf[ pinId ].NvicIsr );
        }
        else
        {
            /* Error during initialization process */
        }

        if( NVIC_REQUEST_OK == nvicReq )
        {
            nvicReq = Nvic_Set_PeriphIrq_Active( exti_PinConf[ pinId ].NvicIrqId );
        }
        else
        {
            /* Error during initialization process */
        }

        if( NVIC_REQUEST_OK == nvicReq )
        {
            retState = EXTI_REQUEST_OK;
        }
        else
        {
            retState = EXTI_REQUEST_ERROR;
        }
    }
    else
    {
        retState = EXTI_REQUEST_ERROR;
    }

    return ( retState );
}


/**
 * \brief Configures external interrupt line to default values and deactivate it.
 *
 * Disables the line interrupt in EXTI, disables both trigger edges, clears
 * pending flags, removes user callback and configures the pin as analog. The
 * NVIC vector is disabled only when no other line sharing the vector
 * (EXTI0_1, EXTI2_3, EXTI4_15) is enabled. NVIC handler stays registered
 * (NVIC module does not accept EXTI_NULL_PTR handler), it is not called while the NVIC
 * vector is disabled.
 *
 * \param extiConfig [in]: Pointer to external interrupt configuration structure. Must not be EXTI_NULL_PTR.
 *
 * \return State of request execution. Returns \ref EXTI_REQUEST_OK if request was
 *         success, otherwise returns \ref EXTI_REQUEST_ERROR.
 */
exti_RequestState_t Exti_Deinit( exti_PeriphConfig_t * const extiConfig )
{
    exti_RequestState_t retState = EXTI_REQUEST_ERROR;

    if( ( EXTI_NULL_PTR != extiConfig           ) &&
        ( EXTI_PIN_CNT  >  extiConfig->ExtiPin  ) &&
        ( EXTI_PORT_CNT >  extiConfig->ExtiPort )    )
    {
        const exti_PinId_t  pinId            = extiConfig->ExtiPin;
        const uint32_t      extiLine         = exti_PinConf[ pinId ].ExtiLine;
        const uint32_t      otherIrqLines    = exti_PinConf[ pinId ].IrqLinesMask & ~extiLine;
        nvic_RequestState_t nvicReq          = NVIC_REQUEST_OK;
        gpio_RequestState_t gpioRequestState = GPIO_REQUEST_ERROR;
        gpio_Config_t       gpioConfig       = { 0u };

        /* -1- Disable EXTI line interrupt and triggers, clear pending flags */
        LL_EXTI_DisableIT_0_31( extiLine );
        LL_EXTI_DisableFallingTrig_0_31( extiLine );
        LL_EXTI_DisableRisingTrig_0_31( extiLine );
        LL_EXTI_ClearFallingFlag_0_31( extiLine );
        LL_EXTI_ClearRisingFlag_0_31( extiLine );

        /* Remove ISR callback address */
        exti_UserCallback[ pinId ].ExtiIsrCallback = EXTI_NULL_PTR;

        /* -2- Disable NVIC vector when not used by other line of the group */
        if( 0u == READ_BIT( EXTI->IMR1, otherIrqLines ) )
        {
            nvicReq = Nvic_Set_PeriphIrq_Inactive( exti_PinConf[ pinId ].NvicIrqId );
        }
        else
        {
            /* Vector is shared with other enabled line */
        }

        /* -3- Configure GPIO pin as analog (default state) */
        gpioConfig.PortId   = exti_PortConf[ extiConfig->ExtiPort ].GpioPortId;
        gpioConfig.PinId    = exti_PinConf[ pinId ].GpioPinId;
        gpioConfig.PinMode  = GPIO_PIN_MODE_ANALOG;
        gpioConfig.PinPull  = GPIO_PIN_PULL_NONE;
        gpioConfig.PinSpeed = GPIO_PIN_SPEED_LOW;

        gpioRequestState = Gpio_Init( &gpioConfig );

        if( ( NVIC_REQUEST_OK == nvicReq          ) &&
            ( GPIO_REQUEST_OK == gpioRequestState )    )
        {
            retState = EXTI_REQUEST_OK;
        }
        else
        {
            retState = EXTI_REQUEST_ERROR;
        }
    }
    else
    {
        retState = EXTI_REQUEST_ERROR;
    }

    return ( retState );
}


/**
 * \brief Main task of module Exti
 *
 * This function shall be called in the main loop of the application or the task
 * scheduler. It shall be called periodically, depending on the module's
 * requirements.
 */
void Exti_Task( void )
{
    return;
}



/**
 * \brief Initialize configuration structure with default values
 *
 * This function will initialize external interrupt on pin GPIOA.0 with
 * following parameters:
 * No internal pull up or down used
 * Pin speed is set to low
 * Falling edge in pin is set as trigger
 * Priority is set to \ref EXTI_DEFAULT_IRQ_PRIO
 * No callback address is used
 *
 * \param extiConfig [out]: Pointer to external interrupt configuration structure. Must not be EXTI_NULL_PTR.
 *
 * \return State of request execution. Returns \ref EXTI_REQUEST_OK if request was
 *         success, otherwise returns \ref EXTI_REQUEST_ERROR.
 */
exti_RequestState_t Exti_Get_DefaultConfig( exti_PeriphConfig_t * const extiConfig )
{
    exti_RequestState_t retState = EXTI_REQUEST_ERROR;

    if( EXTI_NULL_PTR != extiConfig )
    {
        extiConfig->ExtiPin         = EXTI_PIN_0;
        extiConfig->ExtiPort        = EXTI_PORT_A;
        extiConfig->ExtiPinPull     = EXTI_PIN_PULL_NONE;
        extiConfig->ExtiPinSpeed    = EXTI_PIN_SPEED_LOW;
        extiConfig->ExtiPriority    = EXTI_DEFAULT_IRQ_PRIO;
        extiConfig->ExtiTriggerEdge = EXTI_TRIGGER_EDGE_FALLING;
        extiConfig->ExtiCallback    = EXTI_NULL_PTR;

        retState = EXTI_REQUEST_OK;
    }
    else
    {
        retState = EXTI_REQUEST_ERROR;
    }

    return ( retState );
}


/**
 * \brief Activates a peripheral event line (lines 19 .. 36).
 *
 * Enables the line as wake-up with interrupt, event or both. A configurable line
 * requires a trigger edge: both masks are disabled, the rising / falling
 * triggers are set as requested and then the masks are enabled. A direct line
 * requires \ref EXTI_TRIGGER_EDGE_NONE (it has no trigger configuration), only
 * the masks are set. The parameters and the combination of the line type and
 * the trigger edge are checked before any register is written. The NVIC vector
 * of the line belongs to the module of the peripheral, it is not configured
 * here. The EXTI block needs no clock enable.
 *
 * \note Pending flags of a configurable line are not touched (a line pending
 *       from before the activation stays pending) - \ref Exti_Set_LinePendingClear
 *       is the only function that clears them.
 *
 * \param lineId     [in]: Peripheral event line, value from \ref exti_LineId_t.
 * \param lineConfig [in]: Pointer to the line configuration. Must not be EXTI_NULL_PTR.
 *
 * \return State of request execution. Returns \ref EXTI_REQUEST_OK if request was
 *         success, otherwise returns \ref EXTI_REQUEST_ERROR.
 */
exti_RequestState_t Exti_Set_LineActive( exti_LineId_t lineId, const exti_LineConfig_t * const lineConfig )
{
    exti_RequestState_t                 retState = EXTI_REQUEST_ERROR;
    const exti_LineConfStruct_t * const lineConf = Exti_Get_LineConf( lineId );

    if( ( EXTI_NULL_PTR          != lineConf                ) &&
        ( EXTI_NULL_PTR          != lineConfig              ) &&
        ( EXTI_LINE_MODE_BOTH    >= lineConfig->LineMode    ) &&
        ( EXTI_TRIGGER_EDGE_NONE >= lineConfig->TriggerEdge )    )
    {
        const exti_TriggerEdge_t triggerEdge = lineConfig->TriggerEdge;
        exti_FunctionState_t     itState     = EXTI_FUNCTION_INACTIVE;
        exti_FunctionState_t     eventState  = EXTI_FUNCTION_INACTIVE;

        if( EXTI_LINE_TYPE_CONFIGURABLE == lineConf->LineType )
        {
            if( EXTI_TRIGGER_EDGE_NONE != triggerEdge )
            {
                /* -1- Masks are disabled during the trigger configuration */
                Exti_Line_Set_Masks( lineConf, EXTI_FUNCTION_INACTIVE, EXTI_FUNCTION_INACTIVE );

                /* -2- Configure trigger edges, pending flags are not touched */
                Exti_Line_Set_Triggers( lineConf, triggerEdge );

                retState = EXTI_REQUEST_OK;
            }
            else
            {
                /* A configurable line requires a trigger edge */
            }
        }
        else
        {
            if( EXTI_TRIGGER_EDGE_NONE == triggerEdge )
            {
                retState = EXTI_REQUEST_OK;
            }
            else
            {
                /* A direct line has no trigger edge configuration */
            }
        }

        if( EXTI_REQUEST_OK == retState )
        {
            if( EXTI_LINE_MODE_EVENT != lineConfig->LineMode )
            {
                itState = EXTI_FUNCTION_ACTIVE;
            }
            else
            {
                /* Interrupt is not requested */
            }

            if( EXTI_LINE_MODE_INTERRUPT != lineConfig->LineMode )
            {
                eventState = EXTI_FUNCTION_ACTIVE;
            }
            else
            {
                /* Event is not requested */
            }

            /* -3- Enable the requested masks */
            Exti_Line_Set_Masks( lineConf, itState, eventState );
        }
        else
        {
            /* Trigger edge does not match the line type, no register access */
        }
    }
    else
    {
        retState = EXTI_REQUEST_ERROR;
    }

    return ( retState );
}


/**
 * \brief Deactivates a peripheral event line (lines 19 .. 36).
 *
 * Masks the interrupt and the event of the line; triggers of a configurable
 * line are cleared. A direct line has no triggers in the EXTI, only the masks
 * are cleared. Pending flags are not touched in either case - \ref
 * Exti_Set_LinePendingClear is the only function that clears them.
 *
 * \param lineId [in]: Peripheral event line, value from \ref exti_LineId_t.
 *
 * \return State of request execution. Returns \ref EXTI_REQUEST_OK if request was
 *         success, otherwise returns \ref EXTI_REQUEST_ERROR.
 */
exti_RequestState_t Exti_Set_LineInactive( exti_LineId_t lineId )
{
    exti_RequestState_t                 retState = EXTI_REQUEST_ERROR;
    const exti_LineConfStruct_t * const lineConf = Exti_Get_LineConf( lineId );

    if( EXTI_NULL_PTR != lineConf )
    {
        Exti_Line_Set_Masks( lineConf, EXTI_FUNCTION_INACTIVE, EXTI_FUNCTION_INACTIVE );

        if( EXTI_LINE_TYPE_CONFIGURABLE == lineConf->LineType )
        {
            Exti_Line_Set_Triggers( lineConf, EXTI_TRIGGER_EDGE_NONE );
        }
        else
        {
            /* A direct line has no triggers */
        }

        retState = EXTI_REQUEST_OK;
    }
    else
    {
        retState = EXTI_REQUEST_ERROR;
    }

    return ( retState );
}


/**
 * \brief Clears the rising and falling pending flags of a configurable peripheral event line.
 *
 * A direct line has no pending flag in the EXTI (the status is in the
 * peripheral), the request is rejected without a register access.
 *
 * \param lineId [in]: Peripheral event line, value from \ref exti_LineId_t.
 *
 * \return State of request execution. Returns \ref EXTI_REQUEST_OK if request was
 *         success, otherwise returns \ref EXTI_REQUEST_ERROR.
 */
exti_RequestState_t Exti_Set_LinePendingClear( exti_LineId_t lineId )
{
    exti_RequestState_t                 retState = EXTI_REQUEST_ERROR;
    const exti_LineConfStruct_t * const lineConf = Exti_Get_LineConf( lineId );

    if( EXTI_NULL_PTR != lineConf )
    {
        if( EXTI_LINE_TYPE_CONFIGURABLE == lineConf->LineType )
        {
            Exti_Line_Set_PendingClear( lineConf );

            retState = EXTI_REQUEST_OK;
        }
        else
        {
            /* A direct line has no pending flags */
        }
    }
    else
    {
        retState = EXTI_REQUEST_ERROR;
    }

    return ( retState );
}


/**
 * \brief Reports the type of a peripheral event line.
 *
 * No register is accessed.
 *
 * \param lineId   [in]:  Peripheral event line, value from \ref exti_LineId_t.
 * \param lineType [out]: Pointer to the line type. Must not be EXTI_NULL_PTR.
 *
 * \return State of request execution. Returns \ref EXTI_REQUEST_OK if request was
 *         success, otherwise returns \ref EXTI_REQUEST_ERROR.
 */
exti_RequestState_t Exti_Get_LineType( exti_LineId_t lineId, exti_LineType_t * const lineType )
{
    exti_RequestState_t                 retState = EXTI_REQUEST_ERROR;
    const exti_LineConfStruct_t * const lineConf = Exti_Get_LineConf( lineId );

    if( ( EXTI_NULL_PTR != lineConf ) &&
        ( EXTI_NULL_PTR != lineType )    )
    {
        *lineType = lineConf->LineType;

        retState = EXTI_REQUEST_OK;
    }
    else
    {
        retState = EXTI_REQUEST_ERROR;
    }

    return ( retState );
}


/**
 * \brief Reads the pending edge(s) of a configurable peripheral event line.
 *
 * Reads the rising / falling pending flags of the line without clearing them
 * (\ref Exti_Set_LinePendingClear clears them). A direct line has no pending
 * flag in the EXTI, the request is rejected without a register access.
 *
 * \param lineId      [in]:  Peripheral event line, value from \ref exti_LineId_t.
 * \param pendingEdge [out]: Pointer to the pending edge: \ref EXTI_TRIGGER_EDGE_RAISING,
 *                           \ref EXTI_TRIGGER_EDGE_FALLING, \ref EXTI_TRIGGER_EDGE_BOTH or
 *                           \ref EXTI_TRIGGER_EDGE_NONE when no edge is pending. Must not be EXTI_NULL_PTR.
 *
 * \return State of request execution. Returns \ref EXTI_REQUEST_OK if request was
 *         success, otherwise returns \ref EXTI_REQUEST_ERROR.
 */
exti_RequestState_t Exti_Get_LinePending( exti_LineId_t lineId, exti_TriggerEdge_t * const pendingEdge )
{
    exti_RequestState_t                 retState = EXTI_REQUEST_ERROR;
    const exti_LineConfStruct_t * const lineConf = Exti_Get_LineConf( lineId );

    if( ( EXTI_NULL_PTR != lineConf    ) &&
        ( EXTI_NULL_PTR != pendingEdge )    )
    {
        if( EXTI_LINE_TYPE_CONFIGURABLE == lineConf->LineType )
        {
            *pendingEdge = Exti_Line_Get_Pending( lineConf );

            retState = EXTI_REQUEST_OK;
        }
        else
        {
            /* A direct line has no pending flags */
        }
    }
    else
    {
        retState = EXTI_REQUEST_ERROR;
    }

    return ( retState );
}

/* =========================== LOCAL FUNCTIONS ============================== */

/**
 * \brief Returns the table row of a peripheral event line.
 *
 * The line identification is checked against the table size and against the
 * LineId stored in the row, so no register of another line can be accessed.
 *
 * \param lineId [in]: Peripheral event line, value from \ref exti_LineId_t.
 *
 * \return Pointer to the table row, EXTI_NULL_PTR for an unknown line.
 */
static const exti_LineConfStruct_t * Exti_Get_LineConf( exti_LineId_t lineId )
{
    const exti_LineConfStruct_t * lineConf = EXTI_NULL_PTR;

    if( EXTI_LINE_CNT > lineId )
    {
        if( lineId == exti_LineConf[ lineId ].LineId )
        {
            lineConf = &exti_LineConf[ lineId ];
        }
        else
        {
            /* Table row does not match the line identification */
        }
    }
    else
    {
        /* Line identification out of range */
    }

    return ( lineConf );
}


/**
 * \brief Sets the interrupt mask (IMRx) and the event mask (EMRx) of a peripheral event line.
 *
 * \param lineConf   [in]: Table row of the line.
 * \param itState    [in]: Required state of the interrupt mask.
 * \param eventState [in]: Required state of the event mask.
 */
static void Exti_Line_Set_Masks( const exti_LineConfStruct_t * const lineConf,
                                 exti_FunctionState_t                itState,
                                 exti_FunctionState_t                eventState )
{
    const uint32_t lineMask = lineConf->LineMask;

    if( EXTI_LINE_REG_GROUP_0_31 == lineConf->RegGroup )
    {
        if( EXTI_FUNCTION_ACTIVE == itState )
        {
            LL_EXTI_EnableIT_0_31( lineMask );
        }
        else
        {
            LL_EXTI_DisableIT_0_31( lineMask );
        }

        if( EXTI_FUNCTION_ACTIVE == eventState )
        {
            LL_EXTI_EnableEvent_0_31( lineMask );
        }
        else
        {
            LL_EXTI_DisableEvent_0_31( lineMask );
        }
    }
    else
    {
#if defined(LL_EXTI_LINE_36)
        if( EXTI_FUNCTION_ACTIVE == itState )
        {
            LL_EXTI_EnableIT_32_63( lineMask );
        }
        else
        {
            LL_EXTI_DisableIT_32_63( lineMask );
        }

        if( EXTI_FUNCTION_ACTIVE == eventState )
        {
            LL_EXTI_EnableEvent_32_63( lineMask );
        }
        else
        {
            LL_EXTI_DisableEvent_32_63( lineMask );
        }
#else
        /* Lines 32 .. 63 are present on STM32C071 only */
#endif
    }
}


/**
 * \brief Sets the rising (RTSRx) and falling (FTSRx) triggers of a configurable peripheral event line.
 *
 * \param lineConf    [in]: Table row of the line.
 * \param triggerEdge [in]: Required trigger edge(s), \ref EXTI_TRIGGER_EDGE_NONE disables both.
 */
static void Exti_Line_Set_Triggers( const exti_LineConfStruct_t * const lineConf, exti_TriggerEdge_t triggerEdge )
{
    const uint32_t       lineMask     = lineConf->LineMask;
    exti_FunctionState_t risingState  = EXTI_FUNCTION_INACTIVE;
    exti_FunctionState_t fallingState = EXTI_FUNCTION_INACTIVE;

    if( ( EXTI_TRIGGER_EDGE_RAISING == triggerEdge ) ||
        ( EXTI_TRIGGER_EDGE_BOTH    == triggerEdge )    )
    {
        risingState = EXTI_FUNCTION_ACTIVE;
    }
    else
    {
        /* Rising edge is not used */
    }

    if( ( EXTI_TRIGGER_EDGE_FALLING == triggerEdge ) ||
        ( EXTI_TRIGGER_EDGE_BOTH    == triggerEdge )    )
    {
        fallingState = EXTI_FUNCTION_ACTIVE;
    }
    else
    {
        /* Falling edge is not used */
    }

    if( EXTI_LINE_REG_GROUP_0_31 == lineConf->RegGroup )
    {
        if( EXTI_FUNCTION_ACTIVE == risingState )
        {
            LL_EXTI_EnableRisingTrig_0_31( lineMask );
        }
        else
        {
            LL_EXTI_DisableRisingTrig_0_31( lineMask );
        }

        if( EXTI_FUNCTION_ACTIVE == fallingState )
        {
            LL_EXTI_EnableFallingTrig_0_31( lineMask );
        }
        else
        {
            LL_EXTI_DisableFallingTrig_0_31( lineMask );
        }
    }
    else
    {
#if defined(LL_EXTI_LINE_34)
        if( EXTI_FUNCTION_ACTIVE == risingState )
        {
            LL_EXTI_EnableRisingTrig_32_63( lineMask );
        }
        else
        {
            LL_EXTI_DisableRisingTrig_32_63( lineMask );
        }

        if( EXTI_FUNCTION_ACTIVE == fallingState )
        {
            LL_EXTI_EnableFallingTrig_32_63( lineMask );
        }
        else
        {
            LL_EXTI_DisableFallingTrig_32_63( lineMask );
        }
#else
        /* Lines 32 .. 63 are present on STM32C071 only */
#endif
    }
}


/**
 * \brief Clears the rising (RPRx) and falling (FPRx) pending flags of a configurable peripheral event line.
 *
 * \param lineConf [in]: Table row of the line.
 */
static void Exti_Line_Set_PendingClear( const exti_LineConfStruct_t * const lineConf )
{
    const uint32_t lineMask = lineConf->LineMask;

    if( EXTI_LINE_REG_GROUP_0_31 == lineConf->RegGroup )
    {
        LL_EXTI_ClearRisingFlag_0_31( lineMask );
        LL_EXTI_ClearFallingFlag_0_31( lineMask );
    }
    else
    {
#if defined(LL_EXTI_LINE_34)
        LL_EXTI_ClearRisingFlag_32_63( lineMask );
        LL_EXTI_ClearFallingFlag_32_63( lineMask );
#else
        /* Lines 32 .. 63 are present on STM32C071 only */
#endif
    }
}


/**
 * \brief Reads the pending flags of a configurable peripheral event line.
 *
 * \param lineConf [in]: Table row of the line.
 *
 * \return Pending edge(s), \ref EXTI_TRIGGER_EDGE_NONE when no flag is active.
 */
static exti_TriggerEdge_t Exti_Line_Get_Pending( const exti_LineConfStruct_t * const lineConf )
{
    const uint32_t     lineMask    = lineConf->LineMask;
    exti_TriggerEdge_t pendingEdge = EXTI_TRIGGER_EDGE_NONE;
    uint32_t           risingFlag  = 0u;
    uint32_t           fallingFlag = 0u;

    if( EXTI_LINE_REG_GROUP_0_31 == lineConf->RegGroup )
    {
        risingFlag  = LL_EXTI_IsActiveRisingFlag_0_31( lineMask );
        fallingFlag = LL_EXTI_IsActiveFallingFlag_0_31( lineMask );
    }
    else
    {
#if defined(LL_EXTI_LINE_34)
        risingFlag  = LL_EXTI_IsActiveRisingFlag_32_63( lineMask );
        fallingFlag = LL_EXTI_IsActiveFallingFlag_32_63( lineMask );
#else
        /* Lines 32 .. 63 are present on STM32C071 only */
#endif
    }

    if( ( 0u != risingFlag  ) &&
        ( 0u != fallingFlag )    )
    {
        pendingEdge = EXTI_TRIGGER_EDGE_BOTH;
    }
    else if( 0u != risingFlag )
    {
        pendingEdge = EXTI_TRIGGER_EDGE_RAISING;
    }
    else if( 0u != fallingFlag )
    {
        pendingEdge = EXTI_TRIGGER_EDGE_FALLING;
    }
    else
    {
        pendingEdge = EXTI_TRIGGER_EDGE_NONE;
    }

    return ( pendingEdge );
}


/**
 * \brief Common handler of external interrupt lines.
 *
 * Reads rising / falling edge flags of the line, clears every active flag and
 * calls user callback with detected edge (both edges are handled if both flags
 * are active). Flag is cleared before the callback, so a new edge during the
 * callback is not lost. Flags are cleared also without registered callback.
 *
 * \param lineId [in]: External interrupt line identification, value from \ref exti_PinId_t.
 */
static inline void Exti_IsrHandler( exti_PinId_t lineId )
{
    const uint32_t                 extiLine         = exti_PinConf[ lineId ].ExtiLine;
    const uint32_t                 raisingFlagState = LL_EXTI_ReadRisingFlag_0_31( extiLine );
    const uint32_t                 fallingFlagState = LL_EXTI_ReadFallingFlag_0_31( extiLine );
    exti_ExtiIsrCallback_t * const userCallback     = exti_UserCallback[ lineId ].ExtiIsrCallback;

    if( 0u != raisingFlagState )
    {
        LL_EXTI_ClearRisingFlag_0_31( extiLine );

        if( EXTI_NULL_PTR != userCallback )
        {
            userCallback( EXTI_TRIGGER_EDGE_RAISING );
        }
        else
        {
            /* No user callback registered */
        }
    }
    else
    {
        /* Rising edge not detected */
    }

    if( 0u != fallingFlagState )
    {
        LL_EXTI_ClearFallingFlag_0_31( extiLine );

        if( EXTI_NULL_PTR != userCallback )
        {
            userCallback( EXTI_TRIGGER_EDGE_FALLING );
        }
        else
        {
            /* No user callback registered */
        }
    }
    else
    {
        /* Falling edge not detected */
    }
}

/* =========================== INTERRUPT HANDLERS =========================== */

/**
 * \brief External interrupt lines 0 and 1 interrupt service routine (vector EXTI0_1)
 */
static void Exti_Line0_1_IsrHandler( void )
{
    for( uint32_t lineId = EXTI_PIN_0; EXTI_PIN_1 >= lineId; lineId++ )
    {
        Exti_IsrHandler( (exti_PinId_t)lineId );
    }
}


/**
 * \brief External interrupt lines 2 and 3 interrupt service routine (vector EXTI2_3)
 */
static void Exti_Line2_3_IsrHandler( void )
{
    for( uint32_t lineId = EXTI_PIN_2; EXTI_PIN_3 >= lineId; lineId++ )
    {
        Exti_IsrHandler( (exti_PinId_t)lineId );
    }
}


/**
 * \brief External interrupt lines 4 to 15 interrupt service routine (vector EXTI4_15)
 */
static void Exti_Line4_15_IsrHandler( void )
{
    for( uint32_t lineId = EXTI_PIN_4; EXTI_PIN_15 >= lineId; lineId++ )
    {
        Exti_IsrHandler( (exti_PinId_t)lineId );
    }
}

/* ================================ TASKS =================================== */

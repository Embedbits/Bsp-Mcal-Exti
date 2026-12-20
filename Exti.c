/**
 * \author Mr.Nobody
 * \file Exti.c
 * \ingroup Exti
 * \brief External Interrupt module common functionality
 *
 * STM32H7 EXTI specifics:
 *  - GPIO port of the line is selected in SYSCFG EXTICR (SYSCFG clock is
 *    activated by \ref Exti_Init), in SBS EXTICR on STM32H7R / H7S (SBS clock).
 *  - One pending register PR1 (Cortex-M7 registers IMR1 / PR1) for both edges
 *    (write 1 to clear).
 *  - Lines 5 - 9 share NVIC vector EXTI9_5, lines 10 - 15 share EXTI15_10.
 *    Priority of the shared vector is the priority of the last initialized
 *    line of the group. STM32H7R / H7S: every line has its own vector EXTI0 -
 *    EXTI15.
 *  - Peripheral event lines (\ref exti_LineId_t): masks and pending flags of
 *    the core the code runs on - CPU1 registers, CPU2 registers (C2IMR /
 *    C2EMR / C2PR) on the Cortex-M4 of the dual-core lines (CORE_CM4); the
 *    trigger registers are common. The D3 domain pending mask (D3PMR / D3PCR)
 *    is not used.
 */
/* ============================== INCLUDES ================================== */
#include "Exti.h"                           /* Self include                   */
#include "Exti_Port.h"                      /* Own port file include          */
#include "Exti_Types.h"                     /* Module types definitions       */
#include "Nvic_Port.h"                      /* NVIC handler functionality     */
#include "Gpio_Port.h"                      /* GPIO handler functionality     */
#include "Rcc_Port.h"                       /* SYSCFG / SBS clock control     */
#include "Stm32_exti.h"                     /* EXTI Registers definitions     */
#include "Stm32_system.h"                   /* SYSCFG / SBS EXTI source selection */
/* ============================== TYPEDEFS ================================== */

/** \brief External interrupt line configuration structure. */
typedef struct
{
    gpio_PinId_t         GpioPinId;     /**< GPIO pin of the line                  */
    nvic_PeriphIrqList_t NvicIrqId;     /**< NVIC vector of the line               */
    nvic_IsrCallback_t   NvicIsr;       /**< ISR registered in NVIC                */
    uint32_t             SysLine;       /**< SYSCFG (SBS) EXTICR field of the line */
    uint32_t             ExtiLine;      /**< EXTI line bit                         */
    uint32_t             IrqLinesMask;  /**< EXTI lines sharing the NVIC vector    */
}   exti_LinesConfigStruct_t;


/** \brief GPIO port configuration structure. */
typedef struct
{
    exti_PortId_t ExtiPortId;           /**< EXTI port identification              */
    gpio_PortId_t GpioPortId;           /**< GPIO module port identification       */
    uint32_t      SysPortReg;           /**< SYSCFG (SBS) EXTICR value of the port */
}   exti_PortConfigStruct_t;


/** \brief Runtime state of the line. */
typedef struct
{
    exti_PinId_t            ExtiPinId;       /**< Line identification                 */
    exti_ExtiIsrCallback_t *ExtiIsrCallback; /**< User callback, can be EXTI_NULL_PTR */
    exti_TriggerEdge_t      ExtiTriggerEdge; /**< Configured trigger edge(s)          */
    gpio_PortId_t           GpioPortId;      /**< Port connected to the line          */
}   exti_LineState_t;


/** \brief Register group of an EXTI line (32 lines per register) */
typedef enum
{
    EXTI_LINE_REG_GROUP_0_31 = 0u, /**< Lines 0 .. 31: IMR1, EMR1, RTSR1, FTSR1, PR1   */
    EXTI_LINE_REG_GROUP_32_63,     /**< Lines 32 .. 63: IMR2, EMR2, RTSR2, FTSR2, PR2  */
    EXTI_LINE_REG_GROUP_64_95      /**< Lines 64 .. 95: IMR3, EMR3, RTSR3, FTSR3, PR3  */
}   exti_LineRegGroup_t;


/** \brief Configuration of a peripheral event line */
typedef struct
{
    exti_LineId_t       LineId;   /**< Line identification (index check of the table) */
    uint32_t            LineMask; /**< Bit of the line in the registers of its group  */
    exti_LineRegGroup_t RegGroup; /**< Register group of the line                     */
    exti_LineType_t     LineType; /**< Configurable or direct line                    */
}   exti_LineConfStruct_t;

/* ======================== FORWARD DECLARATIONS ============================ */

static inline void          Exti_IsrHandler         ( exti_PinId_t lineId );
static exti_TriggerEdge_t   Exti_Get_DetectedEdge   ( exti_PinId_t lineId );
static void                 Exti_Set_LineSource     ( uint32_t sysPortReg, uint32_t sysLine );

static const exti_LineConfStruct_t * Exti_Get_LineConf     ( exti_LineId_t lineId );
static void                 Exti_Line_Set_Triggers  ( const exti_LineConfStruct_t * const lineConf,
                                                      exti_TriggerEdge_t triggerEdge );
static exti_TriggerEdge_t   Exti_Line_Get_Triggers  ( const exti_LineConfStruct_t * const lineConf );
static void                 Exti_Core_Set_ItMask    ( exti_LineRegGroup_t regGroup,
                                                      uint32_t lineMask,
                                                      exti_FunctionState_t maskState );
static void                 Exti_Core_Set_EventMask ( exti_LineRegGroup_t regGroup,
                                                      uint32_t lineMask,
                                                      exti_FunctionState_t maskState );
static void                 Exti_Core_Set_PendingClear( exti_LineRegGroup_t regGroup, uint32_t lineMask );
static uint32_t             Exti_Core_Get_Pending   ( exti_LineRegGroup_t regGroup, uint32_t lineMask );

static void Exti_Line0_IsrHandler( void );
static void Exti_Line1_IsrHandler( void );
static void Exti_Line2_IsrHandler( void );
static void Exti_Line3_IsrHandler( void );
static void Exti_Line4_IsrHandler( void );
#if defined(STM32H7RS)
static void Exti_Line5_IsrHandler( void );
static void Exti_Line6_IsrHandler( void );
static void Exti_Line7_IsrHandler( void );
static void Exti_Line8_IsrHandler( void );
static void Exti_Line9_IsrHandler( void );
static void Exti_Line10_IsrHandler( void );
static void Exti_Line11_IsrHandler( void );
static void Exti_Line12_IsrHandler( void );
static void Exti_Line13_IsrHandler( void );
static void Exti_Line14_IsrHandler( void );
static void Exti_Line15_IsrHandler( void );
#else
static void Exti_Line5_9_IsrHandler( void );
static void Exti_Line10_15_IsrHandler( void );
#endif

/* ========================== SYMBOLIC CONSTANTS ============================ */

/** Value of major version of SW module */
#define EXTI_MAJOR_VERSION           ( 1u )

/** Value of minor version of SW module */
#define EXTI_MINOR_VERSION           ( 0u )

/** Value of patch version of SW module */
#define EXTI_PATCH_VERSION           ( 0u )

/** Default interrupt priority used by \ref Exti_Get_DefaultConfig */
#define EXTI_DEFAULT_IRQ_PRIO        ( 10u )

#if defined(STM32H7RS)
/** Peripheral holding the EXTI source selection - SBS (STM32H7R / H7S) */
#define EXTI_SYS_RCC_PERIPH          ( RCC_PERIPH_SBS )

/** EXTI source selection value of port A (reset value) */
#define EXTI_SYS_PORT_RESET          ( LL_SBS_EXTI_PORTA )
#else
/** Peripheral holding the EXTI source selection - SYSCFG */
#define EXTI_SYS_RCC_PERIPH          ( RCC_PERIPH_SYSCFG )

/** EXTI source selection value of port A (reset value) */
#define EXTI_SYS_PORT_RESET          ( LL_SYSCFG_EXTI_PORTA )
#endif

/** Lines with own NVIC vector (EXTI0 - EXTI4) */
#define EXTI_IRQ_LINES_0             ( LL_EXTI_LINE_0 )
#define EXTI_IRQ_LINES_1             ( LL_EXTI_LINE_1 )
#define EXTI_IRQ_LINES_2             ( LL_EXTI_LINE_2 )
#define EXTI_IRQ_LINES_3             ( LL_EXTI_LINE_3 )
#define EXTI_IRQ_LINES_4             ( LL_EXTI_LINE_4 )

#if !defined(STM32H7RS)
/** Lines sharing NVIC vector EXTI9_5 */
#define EXTI_IRQ_LINES_5_9           ( LL_EXTI_LINE_5  | LL_EXTI_LINE_6  | LL_EXTI_LINE_7  | \
                                       LL_EXTI_LINE_8  | LL_EXTI_LINE_9                      )

/** Lines sharing NVIC vector EXTI15_10 */
#define EXTI_IRQ_LINES_10_15         ( LL_EXTI_LINE_10 | LL_EXTI_LINE_11 | LL_EXTI_LINE_12 | \
                                       LL_EXTI_LINE_13 | LL_EXTI_LINE_14 | LL_EXTI_LINE_15   )
#endif

/* =============================== MACROS =================================== */

/* ========================== EXPORTED VARIABLES ============================ */

/* =========================== LOCAL VARIABLES ============================== */

/** Runtime state of the lines (written by thread, read by ISR) */
static volatile exti_LineState_t        exti_LineState[ EXTI_PIN_CNT ] =
{
  { .ExtiPinId = EXTI_PIN_0  , .ExtiIsrCallback = EXTI_NULL_PTR , .ExtiTriggerEdge = EXTI_TRIGGER_EDGE_FALLING , .GpioPortId = GPIO_PORT_CNT },
  { .ExtiPinId = EXTI_PIN_1  , .ExtiIsrCallback = EXTI_NULL_PTR , .ExtiTriggerEdge = EXTI_TRIGGER_EDGE_FALLING , .GpioPortId = GPIO_PORT_CNT },
  { .ExtiPinId = EXTI_PIN_2  , .ExtiIsrCallback = EXTI_NULL_PTR , .ExtiTriggerEdge = EXTI_TRIGGER_EDGE_FALLING , .GpioPortId = GPIO_PORT_CNT },
  { .ExtiPinId = EXTI_PIN_3  , .ExtiIsrCallback = EXTI_NULL_PTR , .ExtiTriggerEdge = EXTI_TRIGGER_EDGE_FALLING , .GpioPortId = GPIO_PORT_CNT },
  { .ExtiPinId = EXTI_PIN_4  , .ExtiIsrCallback = EXTI_NULL_PTR , .ExtiTriggerEdge = EXTI_TRIGGER_EDGE_FALLING , .GpioPortId = GPIO_PORT_CNT },
  { .ExtiPinId = EXTI_PIN_5  , .ExtiIsrCallback = EXTI_NULL_PTR , .ExtiTriggerEdge = EXTI_TRIGGER_EDGE_FALLING , .GpioPortId = GPIO_PORT_CNT },
  { .ExtiPinId = EXTI_PIN_6  , .ExtiIsrCallback = EXTI_NULL_PTR , .ExtiTriggerEdge = EXTI_TRIGGER_EDGE_FALLING , .GpioPortId = GPIO_PORT_CNT },
  { .ExtiPinId = EXTI_PIN_7  , .ExtiIsrCallback = EXTI_NULL_PTR , .ExtiTriggerEdge = EXTI_TRIGGER_EDGE_FALLING , .GpioPortId = GPIO_PORT_CNT },
  { .ExtiPinId = EXTI_PIN_8  , .ExtiIsrCallback = EXTI_NULL_PTR , .ExtiTriggerEdge = EXTI_TRIGGER_EDGE_FALLING , .GpioPortId = GPIO_PORT_CNT },
  { .ExtiPinId = EXTI_PIN_9  , .ExtiIsrCallback = EXTI_NULL_PTR , .ExtiTriggerEdge = EXTI_TRIGGER_EDGE_FALLING , .GpioPortId = GPIO_PORT_CNT },
  { .ExtiPinId = EXTI_PIN_10 , .ExtiIsrCallback = EXTI_NULL_PTR , .ExtiTriggerEdge = EXTI_TRIGGER_EDGE_FALLING , .GpioPortId = GPIO_PORT_CNT },
  { .ExtiPinId = EXTI_PIN_11 , .ExtiIsrCallback = EXTI_NULL_PTR , .ExtiTriggerEdge = EXTI_TRIGGER_EDGE_FALLING , .GpioPortId = GPIO_PORT_CNT },
  { .ExtiPinId = EXTI_PIN_12 , .ExtiIsrCallback = EXTI_NULL_PTR , .ExtiTriggerEdge = EXTI_TRIGGER_EDGE_FALLING , .GpioPortId = GPIO_PORT_CNT },
  { .ExtiPinId = EXTI_PIN_13 , .ExtiIsrCallback = EXTI_NULL_PTR , .ExtiTriggerEdge = EXTI_TRIGGER_EDGE_FALLING , .GpioPortId = GPIO_PORT_CNT },
  { .ExtiPinId = EXTI_PIN_14 , .ExtiIsrCallback = EXTI_NULL_PTR , .ExtiTriggerEdge = EXTI_TRIGGER_EDGE_FALLING , .GpioPortId = GPIO_PORT_CNT },
  { .ExtiPinId = EXTI_PIN_15 , .ExtiIsrCallback = EXTI_NULL_PTR , .ExtiTriggerEdge = EXTI_TRIGGER_EDGE_FALLING , .GpioPortId = GPIO_PORT_CNT },
};

/** External interrupt lines configuration array */
static exti_LinesConfigStruct_t const     exti_PinConf[ EXTI_PIN_CNT ] =
{
#if defined(STM32H7RS)
  { .GpioPinId = GPIO_PIN_ID_0 , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI0        , .ExtiLine = LL_EXTI_LINE_0 , .SysLine = LL_SBS_EXTI_LINE0    , .IrqLinesMask = LL_EXTI_LINE_0       , .NvicIsr = Exti_Line0_IsrHandler     },
  { .GpioPinId = GPIO_PIN_ID_1 , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI1        , .ExtiLine = LL_EXTI_LINE_1 , .SysLine = LL_SBS_EXTI_LINE1    , .IrqLinesMask = LL_EXTI_LINE_1       , .NvicIsr = Exti_Line1_IsrHandler     },
  { .GpioPinId = GPIO_PIN_ID_2 , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI2        , .ExtiLine = LL_EXTI_LINE_2 , .SysLine = LL_SBS_EXTI_LINE2    , .IrqLinesMask = LL_EXTI_LINE_2       , .NvicIsr = Exti_Line2_IsrHandler     },
  { .GpioPinId = GPIO_PIN_ID_3 , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI3        , .ExtiLine = LL_EXTI_LINE_3 , .SysLine = LL_SBS_EXTI_LINE3    , .IrqLinesMask = LL_EXTI_LINE_3       , .NvicIsr = Exti_Line3_IsrHandler     },
  { .GpioPinId = GPIO_PIN_ID_4 , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI4        , .ExtiLine = LL_EXTI_LINE_4 , .SysLine = LL_SBS_EXTI_LINE4    , .IrqLinesMask = LL_EXTI_LINE_4       , .NvicIsr = Exti_Line4_IsrHandler     },
  { .GpioPinId = GPIO_PIN_ID_5 , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI5        , .ExtiLine = LL_EXTI_LINE_5 , .SysLine = LL_SBS_EXTI_LINE5    , .IrqLinesMask = LL_EXTI_LINE_5       , .NvicIsr = Exti_Line5_IsrHandler     },
  { .GpioPinId = GPIO_PIN_ID_6 , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI6        , .ExtiLine = LL_EXTI_LINE_6 , .SysLine = LL_SBS_EXTI_LINE6    , .IrqLinesMask = LL_EXTI_LINE_6       , .NvicIsr = Exti_Line6_IsrHandler     },
  { .GpioPinId = GPIO_PIN_ID_7 , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI7        , .ExtiLine = LL_EXTI_LINE_7 , .SysLine = LL_SBS_EXTI_LINE7    , .IrqLinesMask = LL_EXTI_LINE_7       , .NvicIsr = Exti_Line7_IsrHandler     },
  { .GpioPinId = GPIO_PIN_ID_8 , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI8        , .ExtiLine = LL_EXTI_LINE_8 , .SysLine = LL_SBS_EXTI_LINE8    , .IrqLinesMask = LL_EXTI_LINE_8       , .NvicIsr = Exti_Line8_IsrHandler     },
  { .GpioPinId = GPIO_PIN_ID_9 , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI9        , .ExtiLine = LL_EXTI_LINE_9 , .SysLine = LL_SBS_EXTI_LINE9    , .IrqLinesMask = LL_EXTI_LINE_9       , .NvicIsr = Exti_Line9_IsrHandler     },
  { .GpioPinId = GPIO_PIN_ID_10, .NvicIrqId = NVIC_PERIPH_IRQ_EXTI10       , .ExtiLine = LL_EXTI_LINE_10, .SysLine = LL_SBS_EXTI_LINE10   , .IrqLinesMask = LL_EXTI_LINE_10      , .NvicIsr = Exti_Line10_IsrHandler    },
  { .GpioPinId = GPIO_PIN_ID_11, .NvicIrqId = NVIC_PERIPH_IRQ_EXTI11       , .ExtiLine = LL_EXTI_LINE_11, .SysLine = LL_SBS_EXTI_LINE11   , .IrqLinesMask = LL_EXTI_LINE_11      , .NvicIsr = Exti_Line11_IsrHandler    },
  { .GpioPinId = GPIO_PIN_ID_12, .NvicIrqId = NVIC_PERIPH_IRQ_EXTI12       , .ExtiLine = LL_EXTI_LINE_12, .SysLine = LL_SBS_EXTI_LINE12   , .IrqLinesMask = LL_EXTI_LINE_12      , .NvicIsr = Exti_Line12_IsrHandler    },
  { .GpioPinId = GPIO_PIN_ID_13, .NvicIrqId = NVIC_PERIPH_IRQ_EXTI13       , .ExtiLine = LL_EXTI_LINE_13, .SysLine = LL_SBS_EXTI_LINE13   , .IrqLinesMask = LL_EXTI_LINE_13      , .NvicIsr = Exti_Line13_IsrHandler    },
  { .GpioPinId = GPIO_PIN_ID_14, .NvicIrqId = NVIC_PERIPH_IRQ_EXTI14       , .ExtiLine = LL_EXTI_LINE_14, .SysLine = LL_SBS_EXTI_LINE14   , .IrqLinesMask = LL_EXTI_LINE_14      , .NvicIsr = Exti_Line14_IsrHandler    },
  { .GpioPinId = GPIO_PIN_ID_15, .NvicIrqId = NVIC_PERIPH_IRQ_EXTI15       , .ExtiLine = LL_EXTI_LINE_15, .SysLine = LL_SBS_EXTI_LINE15   , .IrqLinesMask = LL_EXTI_LINE_15      , .NvicIsr = Exti_Line15_IsrHandler    },
#else
  { .GpioPinId = GPIO_PIN_ID_0  , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI0     , .ExtiLine = LL_EXTI_LINE_0  , .SysLine = LL_SYSCFG_EXTI_LINE0  , .IrqLinesMask = EXTI_IRQ_LINES_0     , .NvicIsr = Exti_Line0_IsrHandler     },
  { .GpioPinId = GPIO_PIN_ID_1  , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI1     , .ExtiLine = LL_EXTI_LINE_1  , .SysLine = LL_SYSCFG_EXTI_LINE1  , .IrqLinesMask = EXTI_IRQ_LINES_1     , .NvicIsr = Exti_Line1_IsrHandler     },
  { .GpioPinId = GPIO_PIN_ID_2  , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI2     , .ExtiLine = LL_EXTI_LINE_2  , .SysLine = LL_SYSCFG_EXTI_LINE2  , .IrqLinesMask = EXTI_IRQ_LINES_2     , .NvicIsr = Exti_Line2_IsrHandler     },
  { .GpioPinId = GPIO_PIN_ID_3  , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI3     , .ExtiLine = LL_EXTI_LINE_3  , .SysLine = LL_SYSCFG_EXTI_LINE3  , .IrqLinesMask = EXTI_IRQ_LINES_3     , .NvicIsr = Exti_Line3_IsrHandler     },
  { .GpioPinId = GPIO_PIN_ID_4  , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI4     , .ExtiLine = LL_EXTI_LINE_4  , .SysLine = LL_SYSCFG_EXTI_LINE4  , .IrqLinesMask = EXTI_IRQ_LINES_4     , .NvicIsr = Exti_Line4_IsrHandler     },
  { .GpioPinId = GPIO_PIN_ID_5  , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI9_5   , .ExtiLine = LL_EXTI_LINE_5  , .SysLine = LL_SYSCFG_EXTI_LINE5  , .IrqLinesMask = EXTI_IRQ_LINES_5_9   , .NvicIsr = Exti_Line5_9_IsrHandler   },
  { .GpioPinId = GPIO_PIN_ID_6  , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI9_5   , .ExtiLine = LL_EXTI_LINE_6  , .SysLine = LL_SYSCFG_EXTI_LINE6  , .IrqLinesMask = EXTI_IRQ_LINES_5_9   , .NvicIsr = Exti_Line5_9_IsrHandler   },
  { .GpioPinId = GPIO_PIN_ID_7  , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI9_5   , .ExtiLine = LL_EXTI_LINE_7  , .SysLine = LL_SYSCFG_EXTI_LINE7  , .IrqLinesMask = EXTI_IRQ_LINES_5_9   , .NvicIsr = Exti_Line5_9_IsrHandler   },
  { .GpioPinId = GPIO_PIN_ID_8  , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI9_5   , .ExtiLine = LL_EXTI_LINE_8  , .SysLine = LL_SYSCFG_EXTI_LINE8  , .IrqLinesMask = EXTI_IRQ_LINES_5_9   , .NvicIsr = Exti_Line5_9_IsrHandler   },
  { .GpioPinId = GPIO_PIN_ID_9  , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI9_5   , .ExtiLine = LL_EXTI_LINE_9  , .SysLine = LL_SYSCFG_EXTI_LINE9  , .IrqLinesMask = EXTI_IRQ_LINES_5_9   , .NvicIsr = Exti_Line5_9_IsrHandler   },
  { .GpioPinId = GPIO_PIN_ID_10 , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI15_10 , .ExtiLine = LL_EXTI_LINE_10 , .SysLine = LL_SYSCFG_EXTI_LINE10 , .IrqLinesMask = EXTI_IRQ_LINES_10_15 , .NvicIsr = Exti_Line10_15_IsrHandler },
  { .GpioPinId = GPIO_PIN_ID_11 , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI15_10 , .ExtiLine = LL_EXTI_LINE_11 , .SysLine = LL_SYSCFG_EXTI_LINE11 , .IrqLinesMask = EXTI_IRQ_LINES_10_15 , .NvicIsr = Exti_Line10_15_IsrHandler },
  { .GpioPinId = GPIO_PIN_ID_12 , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI15_10 , .ExtiLine = LL_EXTI_LINE_12 , .SysLine = LL_SYSCFG_EXTI_LINE12 , .IrqLinesMask = EXTI_IRQ_LINES_10_15 , .NvicIsr = Exti_Line10_15_IsrHandler },
  { .GpioPinId = GPIO_PIN_ID_13 , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI15_10 , .ExtiLine = LL_EXTI_LINE_13 , .SysLine = LL_SYSCFG_EXTI_LINE13 , .IrqLinesMask = EXTI_IRQ_LINES_10_15 , .NvicIsr = Exti_Line10_15_IsrHandler },
  { .GpioPinId = GPIO_PIN_ID_14 , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI15_10 , .ExtiLine = LL_EXTI_LINE_14 , .SysLine = LL_SYSCFG_EXTI_LINE14 , .IrqLinesMask = EXTI_IRQ_LINES_10_15 , .NvicIsr = Exti_Line10_15_IsrHandler },
  { .GpioPinId = GPIO_PIN_ID_15 , .NvicIrqId = NVIC_PERIPH_IRQ_EXTI15_10 , .ExtiLine = LL_EXTI_LINE_15 , .SysLine = LL_SYSCFG_EXTI_LINE15 , .IrqLinesMask = EXTI_IRQ_LINES_10_15 , .NvicIsr = Exti_Line10_15_IsrHandler },
#endif
};


/** GPIO ports configuration array */
static exti_PortConfigStruct_t const    exti_PortConf[ EXTI_PORT_CNT ] =
{
#if defined(STM32H7RS)
#if defined(GPIOA)
  { .ExtiPortId = EXTI_PORT_A , .GpioPortId = GPIO_PORT_A , .SysPortReg = LL_SBS_EXTI_PORTA },
#endif
#if defined(GPIOB)
  { .ExtiPortId = EXTI_PORT_B , .GpioPortId = GPIO_PORT_B , .SysPortReg = LL_SBS_EXTI_PORTB },
#endif
#if defined(GPIOC)
  { .ExtiPortId = EXTI_PORT_C , .GpioPortId = GPIO_PORT_C , .SysPortReg = LL_SBS_EXTI_PORTC },
#endif
#if defined(GPIOD)
  { .ExtiPortId = EXTI_PORT_D , .GpioPortId = GPIO_PORT_D , .SysPortReg = LL_SBS_EXTI_PORTD },
#endif
#if defined(GPIOE)
  { .ExtiPortId = EXTI_PORT_E , .GpioPortId = GPIO_PORT_E , .SysPortReg = LL_SBS_EXTI_PORTE },
#endif
#if defined(GPIOF)
  { .ExtiPortId = EXTI_PORT_F , .GpioPortId = GPIO_PORT_F , .SysPortReg = LL_SBS_EXTI_PORTF },
#endif
#if defined(GPIOG)
  { .ExtiPortId = EXTI_PORT_G , .GpioPortId = GPIO_PORT_G , .SysPortReg = LL_SBS_EXTI_PORTG },
#endif
#if defined(GPIOH)
  { .ExtiPortId = EXTI_PORT_H , .GpioPortId = GPIO_PORT_H , .SysPortReg = LL_SBS_EXTI_PORTH },
#endif
#if defined(GPIOM)
  { .ExtiPortId = EXTI_PORT_M , .GpioPortId = GPIO_PORT_M , .SysPortReg = LL_SBS_EXTI_PORTM },
#endif
#if defined(GPION)
  { .ExtiPortId = EXTI_PORT_N , .GpioPortId = GPIO_PORT_N , .SysPortReg = LL_SBS_EXTI_PORTN },
#endif
#if defined(GPIOO)
  { .ExtiPortId = EXTI_PORT_O , .GpioPortId = GPIO_PORT_O , .SysPortReg = LL_SBS_EXTI_PORTO },
#endif
#if defined(GPIOP)
  { .ExtiPortId = EXTI_PORT_P , .GpioPortId = GPIO_PORT_P , .SysPortReg = LL_SBS_EXTI_PORTP },
#endif
#else
#if defined(GPIOA)
  { .ExtiPortId = EXTI_PORT_A , .GpioPortId = GPIO_PORT_A , .SysPortReg = LL_SYSCFG_EXTI_PORTA },
#endif
#if defined(GPIOB)
  { .ExtiPortId = EXTI_PORT_B , .GpioPortId = GPIO_PORT_B , .SysPortReg = LL_SYSCFG_EXTI_PORTB },
#endif
#if defined(GPIOC)
  { .ExtiPortId = EXTI_PORT_C , .GpioPortId = GPIO_PORT_C , .SysPortReg = LL_SYSCFG_EXTI_PORTC },
#endif
#if defined(GPIOD)
  { .ExtiPortId = EXTI_PORT_D , .GpioPortId = GPIO_PORT_D , .SysPortReg = LL_SYSCFG_EXTI_PORTD },
#endif
#if defined(GPIOE)
  { .ExtiPortId = EXTI_PORT_E , .GpioPortId = GPIO_PORT_E , .SysPortReg = LL_SYSCFG_EXTI_PORTE },
#endif
#if defined(GPIOF)
  { .ExtiPortId = EXTI_PORT_F , .GpioPortId = GPIO_PORT_F , .SysPortReg = LL_SYSCFG_EXTI_PORTF },
#endif
#if defined(GPIOG)
  { .ExtiPortId = EXTI_PORT_G , .GpioPortId = GPIO_PORT_G , .SysPortReg = LL_SYSCFG_EXTI_PORTG },
#endif
#if defined(GPIOH)
  { .ExtiPortId = EXTI_PORT_H , .GpioPortId = GPIO_PORT_H , .SysPortReg = LL_SYSCFG_EXTI_PORTH },
#endif
#if defined(GPIOI)
  { .ExtiPortId = EXTI_PORT_I , .GpioPortId = GPIO_PORT_I , .SysPortReg = LL_SYSCFG_EXTI_PORTI },
#endif
#if defined(GPIOJ)
  { .ExtiPortId = EXTI_PORT_J , .GpioPortId = GPIO_PORT_J , .SysPortReg = LL_SYSCFG_EXTI_PORTJ },
#endif
#if defined(GPIOK)
  { .ExtiPortId = EXTI_PORT_K , .GpioPortId = GPIO_PORT_K , .SysPortReg = LL_SYSCFG_EXTI_PORTK },
#endif
#endif
};


/** \brief Peripheral event lines in the order of \ref exti_LineId_t (sources: see \ref exti_LineId_t) */
static const exti_LineConfStruct_t exti_LineConf[] =
{
  { .LineId = EXTI_LINE_PVD_AVD    , .LineMask = LL_EXTI_LINE_16 , .RegGroup = EXTI_LINE_REG_GROUP_0_31  , .LineType = EXTI_LINE_TYPE_CONFIGURABLE },
  { .LineId = EXTI_LINE_RTC_ALARM  , .LineMask = LL_EXTI_LINE_17 , .RegGroup = EXTI_LINE_REG_GROUP_0_31  , .LineType = EXTI_LINE_TYPE_CONFIGURABLE },
  { .LineId = EXTI_LINE_RTC_TAMP   , .LineMask = LL_EXTI_LINE_18 , .RegGroup = EXTI_LINE_REG_GROUP_0_31  , .LineType = EXTI_LINE_TYPE_CONFIGURABLE },
  { .LineId = EXTI_LINE_RTC_WKUP   , .LineMask = LL_EXTI_LINE_19 , .RegGroup = EXTI_LINE_REG_GROUP_0_31  , .LineType = EXTI_LINE_TYPE_CONFIGURABLE },
#if defined(COMP1)
  { .LineId = EXTI_LINE_COMP1      , .LineMask = LL_EXTI_LINE_20 , .RegGroup = EXTI_LINE_REG_GROUP_0_31  , .LineType = EXTI_LINE_TYPE_CONFIGURABLE },
#endif
#if defined(COMP2)
  { .LineId = EXTI_LINE_COMP2      , .LineMask = LL_EXTI_LINE_21 , .RegGroup = EXTI_LINE_REG_GROUP_0_31  , .LineType = EXTI_LINE_TYPE_CONFIGURABLE },
#endif
#if defined(LPTIM1)
  { .LineId = EXTI_LINE_LPTIM1     , .LineMask = LL_EXTI_LINE_47 , .RegGroup = EXTI_LINE_REG_GROUP_32_63 , .LineType = EXTI_LINE_TYPE_DIRECT       },
#endif
#if defined(LPTIM2)
  { .LineId = EXTI_LINE_LPTIM2     , .LineMask = LL_EXTI_LINE_48 , .RegGroup = EXTI_LINE_REG_GROUP_32_63 , .LineType = EXTI_LINE_TYPE_DIRECT       },
  { .LineId = EXTI_LINE_LPTIM2_CH1 , .LineMask = LL_EXTI_LINE_49 , .RegGroup = EXTI_LINE_REG_GROUP_32_63 , .LineType = EXTI_LINE_TYPE_CONFIGURABLE },
#endif
#if defined(LPTIM3)
  { .LineId = EXTI_LINE_LPTIM3     , .LineMask = LL_EXTI_LINE_50 , .RegGroup = EXTI_LINE_REG_GROUP_32_63 , .LineType = EXTI_LINE_TYPE_DIRECT       },
  { .LineId = EXTI_LINE_LPTIM3_CH1 , .LineMask = LL_EXTI_LINE_51 , .RegGroup = EXTI_LINE_REG_GROUP_32_63 , .LineType = EXTI_LINE_TYPE_CONFIGURABLE },
#endif
#if defined(LPTIM4)
  { .LineId = EXTI_LINE_LPTIM4     , .LineMask = LL_EXTI_LINE_52 , .RegGroup = EXTI_LINE_REG_GROUP_32_63 , .LineType = EXTI_LINE_TYPE_DIRECT       },
#endif
#if defined(LPTIM5)
  { .LineId = EXTI_LINE_LPTIM5     , .LineMask = LL_EXTI_LINE_53 , .RegGroup = EXTI_LINE_REG_GROUP_32_63 , .LineType = EXTI_LINE_TYPE_DIRECT       },
#endif
#if defined(CEC)
#if defined(STM32H7RS)
  { .LineId = EXTI_LINE_CEC_WKUP   , .LineMask = LL_EXTI_LINE_54 , .RegGroup = EXTI_LINE_REG_GROUP_32_63 , .LineType = EXTI_LINE_TYPE_CONFIGURABLE },
#else
  { .LineId = EXTI_LINE_CEC_WKUP   , .LineMask = LL_EXTI_LINE_85 , .RegGroup = EXTI_LINE_REG_GROUP_64_95 , .LineType = EXTI_LINE_TYPE_CONFIGURABLE },
#endif /* STM32H7RS */
#endif
#if defined(DTS)
#if defined(STM32H7RS)
  { .LineId = EXTI_LINE_DTS_WKUP   , .LineMask = LL_EXTI_LINE_77 , .RegGroup = EXTI_LINE_REG_GROUP_64_95 , .LineType = EXTI_LINE_TYPE_DIRECT       },
#else
  { .LineId = EXTI_LINE_DTS_WKUP   , .LineMask = LL_EXTI_LINE_88 , .RegGroup = EXTI_LINE_REG_GROUP_64_95 , .LineType = EXTI_LINE_TYPE_DIRECT       },
#endif /* STM32H7RS */
#endif
};

_Static_assert( ( sizeof( exti_LineConf ) / sizeof( exti_LineConf[ 0u ] ) ) == EXTI_LINE_CNT,
                "Exti: exti_LineConf has incorrect size." );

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
 * Activates SYSCFG clock (SBS on STM32H7R / H7S), configures the GPIO pin as
 * input, connects it to the EXTI line (EXTICR), configures trigger edges, clears
 * pending flag of the line and enables the line interrupt in EXTI and NVIC.
 *
 * \note Lines 5 - 9 and 10 - 15 share one NVIC vector - the priority of the
 *       vector is set by the last initialized line of the group (own vector of
 *       every line on STM32H7R / H7S).
 *
 * \param extiConfig [in]: Pointer to external interrupt configuration structure. Must not be EXTI_NULL_PTR.
 *
 * \return State of request execution. Returns \ref EXTI_REQUEST_OK if request was
 *         success, otherwise returns \ref EXTI_REQUEST_ERROR.
 */
exti_RequestState_t Exti_Init( exti_PeriphConfig_t * const extiConfig )
{
    exti_RequestState_t retState = EXTI_REQUEST_ERROR;

    if( ( EXTI_NULL_PTR             != extiConfig                  ) &&
        ( EXTI_PIN_CNT               > extiConfig->ExtiPin         ) &&
        ( EXTI_PORT_CNT              > extiConfig->ExtiPort        ) &&
        ( EXTI_PIN_PULL_DOWN        >= extiConfig->ExtiPinPull     ) &&
        ( EXTI_PIN_SPEED_VERY_HIGH  >= extiConfig->ExtiPinSpeed    ) &&
        ( EXTI_TRIGGER_EDGE_BOTH    >= extiConfig->ExtiTriggerEdge )    )
    {
        const exti_PinId_t  pinId            = extiConfig->ExtiPin;
        const uint32_t      extiLine         = exti_PinConf[ pinId ].ExtiLine;
        rcc_RequestState_t  rccRequestState  = RCC_REQUEST_ERROR;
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

        /* -1- SYSCFG / SBS clock - EXTICR is not writable without it */
        rccRequestState = Rcc_Set_PeriphActive( EXTI_SYS_RCC_PERIPH );

        /* -2- Configure GPIO pin as input */
        if( RCC_REQUEST_OK == rccRequestState )
        {
            gpioRequestState = Gpio_Init( &gpioConfig );
        }
        else
        {
            /* SYSCFG / SBS clock activation failed */
        }

        if( GPIO_REQUEST_OK == gpioRequestState )
        {
            /* Line interrupt is disabled during configuration (mask of the own core) */
            Exti_Core_Set_ItMask( EXTI_LINE_REG_GROUP_0_31, extiLine, EXTI_FUNCTION_INACTIVE );

            /* Store line runtime state */
            exti_LineState[ pinId ].ExtiIsrCallback = extiConfig->ExtiCallback;
            exti_LineState[ pinId ].ExtiTriggerEdge = extiConfig->ExtiTriggerEdge;
            exti_LineState[ pinId ].GpioPortId      = gpioConfig.PortId;

            /* -3- Connect External Line to the GPIO */
            Exti_Set_LineSource( exti_PortConf[ extiConfig->ExtiPort ].SysPortReg, exti_PinConf[ pinId ].SysLine );

            /* -4- Configure trigger edges */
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

            /* -5- Clear pending flag of previous configuration and enable line interrupt (own core) */
            Exti_Core_Set_PendingClear( EXTI_LINE_REG_GROUP_0_31, extiLine );

            Exti_Core_Set_ItMask( EXTI_LINE_REG_GROUP_0_31, extiLine, EXTI_FUNCTION_ACTIVE );

            /* -6- Configure NVIC */
            nvicReq = Nvic_Set_PeriphIrq_Prio( exti_PinConf[ pinId ].NvicIrqId, (nvic_IrqPrio_t)extiConfig->ExtiPriority );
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
 * Disables the line interrupt and both trigger edges in EXTI, clears pending
 * flag, removes user callback, connects the line back to port A (reset value)
 * and configures the pin as analog. NVIC vector is disabled only when no other
 * line sharing the vector (EXTI9_5, EXTI15_10) is enabled (always on STM32H7R /
 * H7S - own vector of every line). NVIC handler stays
 * registered (NVIC module does not accept EXTI_NULL_PTR handler), it is not called
 * while the NVIC vector is disabled.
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
        ( EXTI_PIN_CNT   > extiConfig->ExtiPin  ) &&
        ( EXTI_PORT_CNT  > extiConfig->ExtiPort )    )
    {
        const exti_PinId_t  pinId            = extiConfig->ExtiPin;
        const uint32_t      extiLine         = exti_PinConf[ pinId ].ExtiLine;
        const uint32_t      otherIrqLines    = exti_PinConf[ pinId ].IrqLinesMask & ~extiLine;
        nvic_RequestState_t nvicReq          = NVIC_REQUEST_OK;
        gpio_RequestState_t gpioRequestState = GPIO_REQUEST_ERROR;
        gpio_Config_t       gpioConfig       = { 0u };

        /* -1- Disable EXTI line interrupt (own core) and triggers, clear pending flag (own core) */
        Exti_Core_Set_ItMask( EXTI_LINE_REG_GROUP_0_31, extiLine, EXTI_FUNCTION_INACTIVE );
        LL_EXTI_DisableFallingTrig_0_31( extiLine );
        LL_EXTI_DisableRisingTrig_0_31( extiLine );
        Exti_Core_Set_PendingClear( EXTI_LINE_REG_GROUP_0_31, extiLine );

        /* Remove line runtime state */
        exti_LineState[ pinId ].ExtiIsrCallback = EXTI_NULL_PTR;
        exti_LineState[ pinId ].ExtiTriggerEdge = EXTI_TRIGGER_EDGE_FALLING;
        exti_LineState[ pinId ].GpioPortId      = GPIO_PORT_CNT;

        /* -2- Connect the line to reset port A */
        Exti_Set_LineSource( EXTI_SYS_PORT_RESET, exti_PinConf[ pinId ].SysLine );

        /* -3- Disable NVIC vector when not used by other line of the group */
        if( 0u == READ_BIT( EXTI->IMR1, otherIrqLines ) )      /* Interrupt mask of Cortex-M7 (CPU1) */
        {
            nvicReq = Nvic_Set_PeriphIrq_Inactive( exti_PinConf[ pinId ].NvicIrqId );
        }
        else
        {
            /* Vector is shared with other enabled line */
        }

        /* -4- Configure GPIO pin as analog (default state) */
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
 * \brief Activates a peripheral event line (\ref exti_LineId_t).
 *
 * Enables the line as wake-up with interrupt, event or both for the core the
 * code runs on (CPU1 registers, CPU2 registers on the Cortex-M4 of the
 * dual-core lines). A configurable line requires a trigger edge: both masks
 * are disabled, the rising / falling triggers are set as requested and then
 * the masks are enabled. A direct line requires \ref EXTI_TRIGGER_EDGE_NONE
 * (it has no trigger configuration), only the masks are set. The parameters
 * and the combination of the line type and the trigger edge are checked
 * before any register is written. The NVIC vector of the line belongs to the
 * module of the peripheral, it is not configured here. The EXTI block needs
 * no clock enable.
 *
 * \note The pending flag of a configurable line is not touched (a line pending
 *       from before the activation stays pending) - \ref Exti_Set_LinePendingClear
 *       is the only function that clears it. The trigger registers are common
 *       for both cores of the dual-core lines.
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
                Exti_Core_Set_ItMask( lineConf->RegGroup, lineConf->LineMask, EXTI_FUNCTION_INACTIVE );
                Exti_Core_Set_EventMask( lineConf->RegGroup, lineConf->LineMask, EXTI_FUNCTION_INACTIVE );

                /* -2- Configure trigger edges, the pending flag is not touched */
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
            Exti_Core_Set_ItMask( lineConf->RegGroup, lineConf->LineMask, itState );
            Exti_Core_Set_EventMask( lineConf->RegGroup, lineConf->LineMask, eventState );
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
 * \brief Deactivates a peripheral event line (\ref exti_LineId_t).
 *
 * Masks the interrupt and the event of the line for the core the code runs on;
 * triggers of a configurable line are cleared. A direct line has no triggers in
 * the EXTI, only the masks are cleared. The pending flag is not touched in either
 * case - \ref Exti_Set_LinePendingClear is the only function that clears it.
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
        Exti_Core_Set_ItMask( lineConf->RegGroup, lineConf->LineMask, EXTI_FUNCTION_INACTIVE );
        Exti_Core_Set_EventMask( lineConf->RegGroup, lineConf->LineMask, EXTI_FUNCTION_INACTIVE );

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
 * \brief Clears the pending flag of a configurable peripheral event line.
 *
 * The pending flag of the core the code runs on is cleared (PR, C2PR on the
 * Cortex-M4 of the dual-core lines). A direct line has no pending flag in the
 * EXTI (the status is in the peripheral), the request is rejected without a
 * register access.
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
            Exti_Core_Set_PendingClear( lineConf->RegGroup, lineConf->LineMask );

            retState = EXTI_REQUEST_OK;
        }
        else
        {
            /* A direct line has no pending flag */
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
 * \brief Reads the pending state of a configurable peripheral event line.
 *
 * STM32H7 has one pending flag per line for both edges: a pending line reports
 * its configured trigger edge(s) (\ref EXTI_TRIGGER_EDGE_RAISING, \ref
 * EXTI_TRIGGER_EDGE_FALLING or \ref EXTI_TRIGGER_EDGE_BOTH), a line that is not
 * pending reports \ref EXTI_TRIGGER_EDGE_NONE. The flag of the core the code runs
 * on is read and not cleared (\ref Exti_Set_LinePendingClear clears it). A direct
 * line has no pending flag in the EXTI, the request is rejected without a register
 * access.
 *
 * \param lineId      [in]:  Peripheral event line, value from \ref exti_LineId_t.
 * \param pendingEdge [out]: Pointer to the pending edge(s). Must not be EXTI_NULL_PTR.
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
            const uint32_t pendingFlag = Exti_Core_Get_Pending( lineConf->RegGroup, lineConf->LineMask );

            if( 0u != pendingFlag )
            {
                *pendingEdge = Exti_Line_Get_Triggers( lineConf );
            }
            else
            {
                *pendingEdge = EXTI_TRIGGER_EDGE_NONE;
            }

            retState = EXTI_REQUEST_OK;
        }
        else
        {
            /* A direct line has no pending flag */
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
 * \brief Common handler of external interrupt lines.
 *
 * Clears pending flag of the line (also without registered callback) and calls
 * user callback with detected edge. Flag is cleared before the callback, so a
 * new edge during the callback is not lost.
 *
 * \param lineId [in]: External interrupt line identification, value from \ref exti_PinId_t.
 */
static inline void Exti_IsrHandler( exti_PinId_t lineId )
{
    const uint32_t extiLine    = exti_PinConf[ lineId ].ExtiLine;
    const uint32_t pendingFlag = Exti_Core_Get_Pending( EXTI_LINE_REG_GROUP_0_31, extiLine );

    if( 0u != pendingFlag )
    {
        Exti_Core_Set_PendingClear( EXTI_LINE_REG_GROUP_0_31, extiLine );

        exti_ExtiIsrCallback_t * const userCallback = exti_LineState[ lineId ].ExtiIsrCallback;

        if( EXTI_NULL_PTR != userCallback )
        {
            userCallback( Exti_Get_DetectedEdge( lineId ) );
        }
        else
        {
            /* No user callback registered */
        }
    }
    else
    {
        /* Flag inactive */
    }
}


/**
 * \brief Connects the EXTI line to the GPIO port (SYSCFG EXTICR, SBS EXTICR on
 *        STM32H7R / H7S).
 *
 * \param sysPortReg [in]: EXTICR value of the port
 * \param sysLine    [in]: EXTICR field of the line
 */
static void Exti_Set_LineSource( uint32_t sysPortReg, uint32_t sysLine )
{
#if defined(STM32H7RS)
    LL_SBS_SetEXTISource( sysPortReg, sysLine );
#else
    LL_SYSCFG_SetEXTISource( sysPortReg, sysLine );
#endif
}


/**
 * \brief Returns edge which triggered the line interrupt.
 *
 * STM32H7 EXTI has one pending flag for both edges. Line configured for one
 * edge reports the configured edge. Line configured for both edges reports
 * the edge according to the actual pin level (high - rising, low - falling).
 *
 * \param lineId [in]: External interrupt line identification, value from \ref exti_PinId_t.
 *
 * \return Detected edge - \ref EXTI_TRIGGER_EDGE_FALLING or \ref EXTI_TRIGGER_EDGE_RAISING.
 */
static exti_TriggerEdge_t Exti_Get_DetectedEdge( exti_PinId_t lineId )
{
    exti_TriggerEdge_t retEdge = exti_LineState[ lineId ].ExtiTriggerEdge;

    if( EXTI_TRIGGER_EDGE_BOTH == retEdge )
    {
        gpio_PinLevel_t pinLevel = GPIO_PIN_LEVEL_LOW;

        const gpio_RequestState_t gpioRequestState = Gpio_Get_PinLevel( exti_LineState[ lineId ].GpioPortId, exti_PinConf[ lineId ].GpioPinId, &pinLevel );

        if( ( GPIO_REQUEST_OK     == gpioRequestState ) &&
            ( GPIO_PIN_LEVEL_HIGH == pinLevel         )    )
        {
            retEdge = EXTI_TRIGGER_EDGE_RAISING;
        }
        else
        {
            retEdge = EXTI_TRIGGER_EDGE_FALLING;
        }
    }
    else
    {
        /* Single edge configured - reported as is */
    }

    return ( retEdge );
}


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
 * \brief Sets the rising (RTSRx) and falling (FTSRx) triggers of a configurable peripheral event line.
 *
 * The trigger registers are common for both cores of the dual-core lines.
 * STM32H7R / H7S have no trigger registers for the lines 64 .. 95 (no configurable
 * line in that group).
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
    else if( EXTI_LINE_REG_GROUP_32_63 == lineConf->RegGroup )
    {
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
    }
    else
    {
#if defined(STM32H7RS)
        /* STM32H7R / H7S: no trigger registers for the lines 64 .. 95 */
#else
        if( EXTI_FUNCTION_ACTIVE == risingState )
        {
            LL_EXTI_EnableRisingTrig_64_95( lineMask );
        }
        else
        {
            LL_EXTI_DisableRisingTrig_64_95( lineMask );
        }

        if( EXTI_FUNCTION_ACTIVE == fallingState )
        {
            LL_EXTI_EnableFallingTrig_64_95( lineMask );
        }
        else
        {
            LL_EXTI_DisableFallingTrig_64_95( lineMask );
        }
#endif /* STM32H7RS */
    }
}


/**
 * \brief Reads the configured trigger edge(s) of a configurable peripheral event line.
 *
 * \param lineConf [in]: Table row of the line.
 *
 * \return Configured edge(s), \ref EXTI_TRIGGER_EDGE_NONE when no trigger is enabled.
 */
static exti_TriggerEdge_t Exti_Line_Get_Triggers( const exti_LineConfStruct_t * const lineConf )
{
    const uint32_t     lineMask   = lineConf->LineMask;
    uint32_t           risingBit  = 0u;
    uint32_t           fallingBit = 0u;
    exti_TriggerEdge_t retEdge    = EXTI_TRIGGER_EDGE_NONE;

    if( EXTI_LINE_REG_GROUP_0_31 == lineConf->RegGroup )
    {
        risingBit  = LL_EXTI_IsEnabledRisingTrig_0_31( lineMask );
        fallingBit = LL_EXTI_IsEnabledFallingTrig_0_31( lineMask );
    }
    else if( EXTI_LINE_REG_GROUP_32_63 == lineConf->RegGroup )
    {
        risingBit  = LL_EXTI_IsEnabledRisingTrig_32_63( lineMask );
        fallingBit = LL_EXTI_IsEnabledFallingTrig_32_63( lineMask );
    }
    else
    {
#if defined(STM32H7RS)
        /* STM32H7R / H7S: no trigger registers for the lines 64 .. 95 */
#else
        risingBit  = LL_EXTI_IsEnabledRisingTrig_64_95( lineMask );
        fallingBit = LL_EXTI_IsEnabledFallingTrig_64_95( lineMask );
#endif /* STM32H7RS */
    }

    if( ( 0u != risingBit  ) &&
        ( 0u != fallingBit )    )
    {
        retEdge = EXTI_TRIGGER_EDGE_BOTH;
    }
    else if( 0u != risingBit )
    {
        retEdge = EXTI_TRIGGER_EDGE_RAISING;
    }
    else if( 0u != fallingBit )
    {
        retEdge = EXTI_TRIGGER_EDGE_FALLING;
    }
    else
    {
        retEdge = EXTI_TRIGGER_EDGE_NONE;
    }

    return ( retEdge );
}


/**
 * \brief Sets the interrupt mask of EXTI lines for the core the code runs on.
 *
 * CPU1 registers (IMRx) on the Cortex-M7 and the single-core lines, CPU2 registers
 * (C2IMRx) on the Cortex-M4 of the dual-core lines (CMSIS CORE_CM4).
 *
 * \param regGroup  [in]: Register group of the lines.
 * \param lineMask  [in]: Bits of the lines in the register of the group.
 * \param maskState [in]: Required state of the interrupt mask.
 */
static void Exti_Core_Set_ItMask( exti_LineRegGroup_t regGroup, uint32_t lineMask, exti_FunctionState_t maskState )
{
    if( EXTI_FUNCTION_ACTIVE == maskState )
    {
        if( EXTI_LINE_REG_GROUP_0_31 == regGroup )
        {
#if defined(CORE_CM4)
            LL_C2_EXTI_EnableIT_0_31( lineMask );
#else
            LL_EXTI_EnableIT_0_31( lineMask );
#endif /* CORE_CM4 */
        }
        else if( EXTI_LINE_REG_GROUP_32_63 == regGroup )
        {
#if defined(CORE_CM4)
            LL_C2_EXTI_EnableIT_32_63( lineMask );
#else
            LL_EXTI_EnableIT_32_63( lineMask );
#endif /* CORE_CM4 */
        }
        else
        {
#if defined(CORE_CM4)
            LL_C2_EXTI_EnableIT_64_95( lineMask );
#else
            LL_EXTI_EnableIT_64_95( lineMask );
#endif /* CORE_CM4 */
        }
    }
    else
    {
        if( EXTI_LINE_REG_GROUP_0_31 == regGroup )
        {
#if defined(CORE_CM4)
            LL_C2_EXTI_DisableIT_0_31( lineMask );
#else
            LL_EXTI_DisableIT_0_31( lineMask );
#endif /* CORE_CM4 */
        }
        else if( EXTI_LINE_REG_GROUP_32_63 == regGroup )
        {
#if defined(CORE_CM4)
            LL_C2_EXTI_DisableIT_32_63( lineMask );
#else
            LL_EXTI_DisableIT_32_63( lineMask );
#endif /* CORE_CM4 */
        }
        else
        {
#if defined(CORE_CM4)
            LL_C2_EXTI_DisableIT_64_95( lineMask );
#else
            LL_EXTI_DisableIT_64_95( lineMask );
#endif /* CORE_CM4 */
        }
    }
}


/**
 * \brief Sets the event mask of EXTI lines for the core the code runs on.
 *
 * CPU1 registers (EMRx) on the Cortex-M7 and the single-core lines, CPU2 registers
 * (C2EMRx) on the Cortex-M4 of the dual-core lines (CMSIS CORE_CM4).
 *
 * \param regGroup  [in]: Register group of the lines.
 * \param lineMask  [in]: Bits of the lines in the register of the group.
 * \param maskState [in]: Required state of the event mask.
 */
static void Exti_Core_Set_EventMask( exti_LineRegGroup_t regGroup, uint32_t lineMask, exti_FunctionState_t maskState )
{
    if( EXTI_FUNCTION_ACTIVE == maskState )
    {
        if( EXTI_LINE_REG_GROUP_0_31 == regGroup )
        {
#if defined(CORE_CM4)
            LL_C2_EXTI_EnableEvent_0_31( lineMask );
#else
            LL_EXTI_EnableEvent_0_31( lineMask );
#endif /* CORE_CM4 */
        }
        else if( EXTI_LINE_REG_GROUP_32_63 == regGroup )
        {
#if defined(CORE_CM4)
            LL_C2_EXTI_EnableEvent_32_63( lineMask );
#else
            LL_EXTI_EnableEvent_32_63( lineMask );
#endif /* CORE_CM4 */
        }
        else
        {
#if defined(CORE_CM4)
            LL_C2_EXTI_EnableEvent_64_95( lineMask );
#else
            LL_EXTI_EnableEvent_64_95( lineMask );
#endif /* CORE_CM4 */
        }
    }
    else
    {
        if( EXTI_LINE_REG_GROUP_0_31 == regGroup )
        {
#if defined(CORE_CM4)
            LL_C2_EXTI_DisableEvent_0_31( lineMask );
#else
            LL_EXTI_DisableEvent_0_31( lineMask );
#endif /* CORE_CM4 */
        }
        else if( EXTI_LINE_REG_GROUP_32_63 == regGroup )
        {
#if defined(CORE_CM4)
            LL_C2_EXTI_DisableEvent_32_63( lineMask );
#else
            LL_EXTI_DisableEvent_32_63( lineMask );
#endif /* CORE_CM4 */
        }
        else
        {
#if defined(CORE_CM4)
            LL_C2_EXTI_DisableEvent_64_95( lineMask );
#else
            LL_EXTI_DisableEvent_64_95( lineMask );
#endif /* CORE_CM4 */
        }
    }
}


/**
 * \brief Clears the pending flag of EXTI lines for the core the code runs on (write 1 to clear).
 *
 * CPU1 registers (PRx) on the Cortex-M7 and the single-core lines, CPU2 registers
 * (C2PRx) on the Cortex-M4 of the dual-core lines (CMSIS CORE_CM4). STM32H7R / H7S
 * have no pending register for the lines 64 .. 95.
 *
 * \param regGroup [in]: Register group of the lines.
 * \param lineMask [in]: Bits of the lines in the register of the group.
 */
static void Exti_Core_Set_PendingClear( exti_LineRegGroup_t regGroup, uint32_t lineMask )
{
    if( EXTI_LINE_REG_GROUP_0_31 == regGroup )
    {
#if defined(CORE_CM4)
        LL_C2_EXTI_ClearFlag_0_31( lineMask );
#else
        LL_EXTI_ClearFlag_0_31( lineMask );
#endif /* CORE_CM4 */
    }
    else if( EXTI_LINE_REG_GROUP_32_63 == regGroup )
    {
#if defined(CORE_CM4)
        LL_C2_EXTI_ClearFlag_32_63( lineMask );
#else
        LL_EXTI_ClearFlag_32_63( lineMask );
#endif /* CORE_CM4 */
    }
    else
    {
#if defined(STM32H7RS)
        /* STM32H7R / H7S: no pending register for the lines 64 .. 95 */
#elif defined(CORE_CM4)
        LL_C2_EXTI_ClearFlag_64_95( lineMask );
#else
        LL_EXTI_ClearFlag_64_95( lineMask );
#endif /* STM32H7RS */
    }
}


/**
 * \brief Reads the pending flag of EXTI lines for the core the code runs on.
 *
 * CPU1 registers (PRx) on the Cortex-M7 and the single-core lines, CPU2 registers
 * (C2PRx) on the Cortex-M4 of the dual-core lines (CMSIS CORE_CM4). STM32H7R / H7S
 * have no pending register for the lines 64 .. 95 (reported as not pending).
 *
 * \param regGroup [in]: Register group of the lines.
 * \param lineMask [in]: Bits of the lines in the register of the group.
 *
 * \return 1 when a line of the mask is pending, otherwise 0.
 */
static uint32_t Exti_Core_Get_Pending( exti_LineRegGroup_t regGroup, uint32_t lineMask )
{
    uint32_t pendingFlag = 0u;

    if( EXTI_LINE_REG_GROUP_0_31 == regGroup )
    {
#if defined(CORE_CM4)
        pendingFlag = LL_C2_EXTI_IsActiveFlag_0_31( lineMask );
#else
        pendingFlag = LL_EXTI_IsActiveFlag_0_31( lineMask );
#endif /* CORE_CM4 */
    }
    else if( EXTI_LINE_REG_GROUP_32_63 == regGroup )
    {
#if defined(CORE_CM4)
        pendingFlag = LL_C2_EXTI_IsActiveFlag_32_63( lineMask );
#else
        pendingFlag = LL_EXTI_IsActiveFlag_32_63( lineMask );
#endif /* CORE_CM4 */
    }
    else
    {
#if defined(STM32H7RS)
        /* STM32H7R / H7S: no pending register for the lines 64 .. 95 */
#elif defined(CORE_CM4)
        pendingFlag = LL_C2_EXTI_IsActiveFlag_64_95( lineMask );
#else
        pendingFlag = LL_EXTI_IsActiveFlag_64_95( lineMask );
#endif /* STM32H7RS */
    }

    return ( pendingFlag );
}


/* =========================== INTERRUPT HANDLERS =========================== */

/**
 * \brief External interrupt line 0 interrupt service routine
 */
static void Exti_Line0_IsrHandler( void )
{
    Exti_IsrHandler( EXTI_PIN_0 );
}


/**
 * \brief External interrupt line 1 interrupt service routine
 */
static void Exti_Line1_IsrHandler( void )
{
    Exti_IsrHandler( EXTI_PIN_1 );
}


/**
 * \brief External interrupt line 2 interrupt service routine
 */
static void Exti_Line2_IsrHandler( void )
{
    Exti_IsrHandler( EXTI_PIN_2 );
}


/**
 * \brief External interrupt line 3 interrupt service routine
 */
static void Exti_Line3_IsrHandler( void )
{
    Exti_IsrHandler( EXTI_PIN_3 );
}


/**
 * \brief External interrupt line 4 interrupt service routine
 */
static void Exti_Line4_IsrHandler( void )
{
    Exti_IsrHandler( EXTI_PIN_4 );
}


#if defined(STM32H7RS)
/**
 * \brief External interrupt line 5 interrupt service routine (own vector, STM32H7R / H7S)
 */
static void Exti_Line5_IsrHandler( void )
{
    Exti_IsrHandler( EXTI_PIN_5 );
}


/**
 * \brief External interrupt line 6 interrupt service routine (own vector, STM32H7R / H7S)
 */
static void Exti_Line6_IsrHandler( void )
{
    Exti_IsrHandler( EXTI_PIN_6 );
}


/**
 * \brief External interrupt line 7 interrupt service routine (own vector, STM32H7R / H7S)
 */
static void Exti_Line7_IsrHandler( void )
{
    Exti_IsrHandler( EXTI_PIN_7 );
}


/**
 * \brief External interrupt line 8 interrupt service routine (own vector, STM32H7R / H7S)
 */
static void Exti_Line8_IsrHandler( void )
{
    Exti_IsrHandler( EXTI_PIN_8 );
}


/**
 * \brief External interrupt line 9 interrupt service routine (own vector, STM32H7R / H7S)
 */
static void Exti_Line9_IsrHandler( void )
{
    Exti_IsrHandler( EXTI_PIN_9 );
}


/**
 * \brief External interrupt line 10 interrupt service routine (own vector, STM32H7R / H7S)
 */
static void Exti_Line10_IsrHandler( void )
{
    Exti_IsrHandler( EXTI_PIN_10 );
}


/**
 * \brief External interrupt line 11 interrupt service routine (own vector, STM32H7R / H7S)
 */
static void Exti_Line11_IsrHandler( void )
{
    Exti_IsrHandler( EXTI_PIN_11 );
}


/**
 * \brief External interrupt line 12 interrupt service routine (own vector, STM32H7R / H7S)
 */
static void Exti_Line12_IsrHandler( void )
{
    Exti_IsrHandler( EXTI_PIN_12 );
}


/**
 * \brief External interrupt line 13 interrupt service routine (own vector, STM32H7R / H7S)
 */
static void Exti_Line13_IsrHandler( void )
{
    Exti_IsrHandler( EXTI_PIN_13 );
}


/**
 * \brief External interrupt line 14 interrupt service routine (own vector, STM32H7R / H7S)
 */
static void Exti_Line14_IsrHandler( void )
{
    Exti_IsrHandler( EXTI_PIN_14 );
}


/**
 * \brief External interrupt line 15 interrupt service routine (own vector, STM32H7R / H7S)
 */
static void Exti_Line15_IsrHandler( void )
{
    Exti_IsrHandler( EXTI_PIN_15 );
}
#else
/**
 * \brief External interrupt lines 5 to 9 interrupt service routine
 */
static void Exti_Line5_9_IsrHandler( void )
{
    for( uint32_t lineId = EXTI_PIN_5; EXTI_PIN_9 >= lineId; lineId++ )
    {
        Exti_IsrHandler( (exti_PinId_t)lineId );
    }
}


/**
 * \brief External interrupt lines 10 to 15 interrupt service routine
 */
static void Exti_Line10_15_IsrHandler( void )
{
    for( uint32_t lineId = EXTI_PIN_10; EXTI_PIN_15 >= lineId; lineId++ )
    {
        Exti_IsrHandler( (exti_PinId_t)lineId );
    }
}
#endif

/* ================================ TASKS =================================== */

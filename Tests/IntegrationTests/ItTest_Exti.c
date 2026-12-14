/**
 * \author Mr.Nobody
 * \file ItTest_Exti.c
 * \ingroup Exti
 * \brief Integration tests of External interrupt (EXTI) module on target.
 *
 * Exti module runs on the MCU together with real GPIO, NVIC and RCC modules
 * and hardware. Tests verify behavior which cannot be verified by unit tests
 * (emulated registers): connection of the EXTI line to the selected GPIO port,
 * edge detection, interrupt with callback, NVIC vector shared by several lines
 * (STM32C0: EXTI0_1, EXTI2_3, EXTI4_15), pending flag handling,
 * deinitialization and the peripheral event lines.
 *
 * Edges are generated without external wiring - the EXTI pin is an input and
 * its level is changed by the internal pull-up / pull-down resistor
 * (\ref Gpio_Set_PinPull).
 *
 * Used pins (see board configuration below), all without a function of the
 * board (no LED, button, oscillator, VCP, USB or CAN transceiver), only on the
 * connectors and not wired (floating, the pull resistor defines the level):
 * - IT_EXTI_*        - pin of the tested EXTI line
 * - IT_EXTI_OTHER_*  - pin with the same EXTI line on other port
 * - IT_EXTI_SHARED_* - pin of other EXTI line served by the same NVIC vector
 */

/* ============================= INCLUDES =================================== */
#include "unity.h"                          /* Unity testing framework        */
#include "IntegrationTesting.h"             /* Integration testing on target  */
#include "Exti_Port.h"                      /* Module under test              */
#include "Gpio_Port.h"                      /* Pin level control (pull)       */
/* ============================= TYPEDEFS =================================== */

/* ======================= FORWARD DECLARATIONS ============================= */

static void ItExti_Init_Line       ( exti_PortId_t portId,
                                     exti_TriggerEdge_t triggerEdge,
                                     exti_PinPullCfg_t pinPull,
                                     exti_ExtiIsrCallback_t *callback );
static void ItExti_Set_PinPull     ( gpio_PortId_t portId, gpio_PinPullCfg_t pinPull );
static void ItExti_Wait_Callback   ( uint32_t expectedCnt );
static void ItExti_Callback        ( exti_TriggerEdge_t triggerEdge );

/* ========================= SYMBOLIC CONSTANTS ============================= */

/*----------------------------- Board configuration --------------------------*/
/* Boards are named by their MCU (IT_BOARD_<MCU>, name of the board from the detection), MCUs
 * with the same DEV_ID and flash size share the block (RM0490 Rev 6 Table 178):
 * NUCLEO-C031C6 - DEV_ID 0x453,  32 KB flash (STM32C031x6)
 * NUCLEO-C071RB - DEV_ID 0x493, 128 KB flash (STM32C071xB)
 * NUCLEO-C092RC - DEV_ID 0x44D, 256 KB flash (STM32C091xC / C092xC)
 * Functions of the board pins from the STM32CubeMX board configurations of the three boards. */
#if defined(IT_BOARD_STM32C031x6) || \
    defined(IT_BOARD_STM32C071xB) || \
    defined(IT_BOARD_STM32C091xC) || \
    defined(IT_BOARD_STM32C092xC)

    /** PA4 - EXTI line 4 (NVIC vector EXTI4_15) */
    #define IT_EXTI_PORT                    ( EXTI_PORT_A )
    #define IT_EXTI_PIN                     ( EXTI_PIN_4 )
    #define IT_EXTI_GPIO_PORT               ( GPIO_PORT_A )
    #define IT_EXTI_GPIO_PIN                ( GPIO_PIN_ID_4 )

    /** PB4 - same EXTI line on other port (PB8 is I2C1_SCL of the Arduino connector, PC8 does not exist on
     *  STM32C031C6) */
    #define IT_EXTI_OTHER_PORT              ( EXTI_PORT_B )
    #define IT_EXTI_OTHER_GPIO_PORT         ( GPIO_PORT_B )

    /** PA8 - EXTI line 8, other line of the NVIC vector EXTI4_15 */
    #define IT_EXTI_SHARED_PORT             ( EXTI_PORT_A )
    #define IT_EXTI_SHARED_PIN              ( EXTI_PIN_8 )

#else
    #error "Board of Exti integration tests is not defined (INTEGRATION_TEST_BOARD)."
#endif

/** Count of wait loop iterations until pin level is settled (pull resistor charges pin capacity) */
#define IT_EXTI_SETTLE_LOOPS                ( 2000u )

/** Maximal count of wait loop iterations for callback (timeout) */
#define IT_EXTI_WAIT_LOOPS                  ( 200000u )

/** Size of recorded callback edges */
#define IT_EXTI_EDGE_LOG_SIZE               ( 8u )

/** Positions of the edges in the log of recorded callback edges */
#define IT_EXTI_EDGE_FIRST                  ( 0u )
#define IT_EXTI_EDGE_SECOND                 ( 1u )
#define IT_EXTI_EDGE_THIRD                  ( 2u )

/** Interrupt priority out of the NVIC range (2 priority bits on STM32C0) */
#define IT_EXTI_PRIO_INVALID                ( 0xFFFFu )

/* ============================== MACROS ==================================== */

/* ========================== LOCAL VARIABLES =============================== */

/** Count of callback calls */
static volatile uint32_t            itExti_CallbackCnt;

/** Edges reported by the callback in order of calls */
static volatile exti_TriggerEdge_t  itExti_EdgeLog[ IT_EXTI_EDGE_LOG_SIZE ];

/* ============================= TEST SETUP ================================= */

void setUp( void )
{
    itExti_CallbackCnt = 0u;

    for( uint32_t logIdx = 0u; IT_EXTI_EDGE_LOG_SIZE > logIdx; logIdx++ )
    {
        itExti_EdgeLog[ logIdx ] = EXTI_TRIGGER_EDGE_BOTH;
    }
}


void tearDown( void )
{
    /* Every test case runs after system reset */
}

/* =============================== TESTS ==================================== */

/*------------------------------ Edge detection ------------------------------*/

/**
 * \brief   Rising edge on the EXTI pin calls the callback.
 *
 * \details Initializes the free board pin as EXTI line with rising edge and
 *          pull-down (low level), then switches pull-up to generate rising edge
 *          and waits for the callback.
 *
 * \par Expected results
 * - Callback is called once with EXTI_TRIGGER_EDGE_RAISING.
 */
void It_Exti_Init_RisingEdge_CallbackWithRisingEdge( void )
{
    ItExti_Init_Line( IT_EXTI_PORT, EXTI_TRIGGER_EDGE_RAISING, EXTI_PIN_PULL_DOWN, ItExti_Callback );

    ItExti_Set_PinPull( IT_EXTI_GPIO_PORT, GPIO_PIN_PULL_UP );
    ItExti_Wait_Callback( 1u );

    TEST_ASSERT_EQUAL_UINT32( 1u, itExti_CallbackCnt );
    TEST_ASSERT_EQUAL( EXTI_TRIGGER_EDGE_RAISING, itExti_EdgeLog[ 0u ] );
}


/**
 * \brief   Falling edge on the EXTI pin calls the callback.
 *
 * \details Initializes the line with falling edge and pull-up (high level), then
 *          switches pull-down to generate falling edge.
 *
 * \par Expected results
 * - Callback is called once with EXTI_TRIGGER_EDGE_FALLING.
 */
void It_Exti_Init_FallingEdge_CallbackWithFallingEdge( void )
{
    ItExti_Init_Line( IT_EXTI_PORT, EXTI_TRIGGER_EDGE_FALLING, EXTI_PIN_PULL_UP, ItExti_Callback );

    ItExti_Set_PinPull( IT_EXTI_GPIO_PORT, GPIO_PIN_PULL_DOWN );
    ItExti_Wait_Callback( 1u );

    TEST_ASSERT_EQUAL_UINT32( 1u, itExti_CallbackCnt );
    TEST_ASSERT_EQUAL( EXTI_TRIGGER_EDGE_FALLING, itExti_EdgeLog[ 0u ] );
}


/**
 * \brief   Line configured for rising edge ignores falling edge.
 *
 * \details Initializes the line with rising edge and pull-up (high level):
 * 1. switches pull-down (falling edge),
 * 2. switches pull-up (rising edge).
 *
 * \par Expected results
 * 1. Callback is not called.
 * 2. Callback is called once with EXTI_TRIGGER_EDGE_RAISING.
 */
void It_Exti_Init_RisingEdge_FallingEdgeIgnored( void )
{
    ItExti_Init_Line( IT_EXTI_PORT, EXTI_TRIGGER_EDGE_RAISING, EXTI_PIN_PULL_UP, ItExti_Callback );

    ItExti_Set_PinPull( IT_EXTI_GPIO_PORT, GPIO_PIN_PULL_DOWN );
    ItExti_Wait_Callback( 1u );
    TEST_ASSERT_EQUAL_UINT32( 0u, itExti_CallbackCnt );

    ItExti_Set_PinPull( IT_EXTI_GPIO_PORT, GPIO_PIN_PULL_UP );
    ItExti_Wait_Callback( 1u );
    TEST_ASSERT_EQUAL_UINT32( 1u, itExti_CallbackCnt );
    TEST_ASSERT_EQUAL( EXTI_TRIGGER_EDGE_RAISING, itExti_EdgeLog[ 0u ] );
}


/**
 * \brief   Line configured for both edges reports every edge.
 *
 * \details Initializes the line with both edges and pull-down, then generates
 *          rising, falling and rising edge by pull resistor changes.
 *
 * \par Expected results
 * - Callback is called 3x with edges rising, falling, rising (in this order).
 */
void It_Exti_Init_BothEdges_CallbackForEachEdge( void )
{
    ItExti_Init_Line( IT_EXTI_PORT, EXTI_TRIGGER_EDGE_BOTH, EXTI_PIN_PULL_DOWN, ItExti_Callback );

    ItExti_Set_PinPull( IT_EXTI_GPIO_PORT, GPIO_PIN_PULL_UP );
    ItExti_Wait_Callback( IT_EXTI_EDGE_FIRST + 1u );
    ItExti_Set_PinPull( IT_EXTI_GPIO_PORT, GPIO_PIN_PULL_DOWN );
    ItExti_Wait_Callback( IT_EXTI_EDGE_SECOND + 1u );
    ItExti_Set_PinPull( IT_EXTI_GPIO_PORT, GPIO_PIN_PULL_UP );
    ItExti_Wait_Callback( IT_EXTI_EDGE_THIRD + 1u );

    TEST_ASSERT_EQUAL_UINT32( IT_EXTI_EDGE_THIRD + 1u, itExti_CallbackCnt );
    TEST_ASSERT_EQUAL( EXTI_TRIGGER_EDGE_RAISING, itExti_EdgeLog[ IT_EXTI_EDGE_FIRST  ] );
    TEST_ASSERT_EQUAL( EXTI_TRIGGER_EDGE_FALLING, itExti_EdgeLog[ IT_EXTI_EDGE_SECOND ] );
    TEST_ASSERT_EQUAL( EXTI_TRIGGER_EDGE_RAISING, itExti_EdgeLog[ IT_EXTI_EDGE_THIRD  ] );
}


/**
 * \brief   Exti_Init() configures the GPIO pin as input with selected pull.
 *
 * \details Initializes the line with pull-up and reads the pin configuration and
 *          level by GPIO module after settling time.
 *
 * \par Expected results
 * - Pin mode is input, pull is pull-up.
 * - Pin level is HIGH (floating pin pulled up).
 */
void It_Exti_Init_PinPullUp_PinConfiguredAsInputWithPull( void )
{
    gpio_PinMode_t    pinMode  = GPIO_PIN_MODE_ANALOG;
    gpio_PinPullCfg_t pinPull  = GPIO_PIN_PULL_NONE;
    gpio_PinLevel_t   pinLevel = GPIO_PIN_LEVEL_LOW;

    ItExti_Init_Line( IT_EXTI_PORT, EXTI_TRIGGER_EDGE_RAISING, EXTI_PIN_PULL_UP, ItExti_Callback );

    TEST_ASSERT_EQUAL( GPIO_REQUEST_OK, Gpio_Get_PinMode( IT_EXTI_GPIO_PORT, IT_EXTI_GPIO_PIN, &pinMode ) );
    TEST_ASSERT_EQUAL( GPIO_PIN_MODE_INPUT, pinMode );

    TEST_ASSERT_EQUAL( GPIO_REQUEST_OK, Gpio_Get_PinPull( IT_EXTI_GPIO_PORT, IT_EXTI_GPIO_PIN, &pinPull ) );
    TEST_ASSERT_EQUAL( GPIO_PIN_PULL_UP, pinPull );

    ItExti_Wait_Callback( 1u );
    TEST_ASSERT_EQUAL( GPIO_REQUEST_OK, Gpio_Get_PinLevel( IT_EXTI_GPIO_PORT, IT_EXTI_GPIO_PIN, &pinLevel ) );
    TEST_ASSERT_EQUAL( GPIO_PIN_LEVEL_HIGH, pinLevel );
}

/*---------------------- Port selection and pending flags --------------------*/

/**
 * \brief   EXTI line is connected only to the selected port.
 *
 * \details Initializes the line on the other port (same line number), configures
 *          the pin of the same number on the not selected port as input and
 *          generates rising and falling edge on it. Then generates rising edge on
 *          the pin of the selected port.
 *
 * \par Expected results
 * - Edges on the not selected port do not call the callback.
 * - Edge on the selected port calls the callback once with rising edge.
 */
void It_Exti_Init_OtherPortSameLine_EdgeOnPinIgnored( void )
{
    gpio_Config_t gpioConfig = { 0u };

    /* Line connected to other port */
    ItExti_Init_Line( IT_EXTI_OTHER_PORT, EXTI_TRIGGER_EDGE_BOTH, EXTI_PIN_PULL_DOWN, ItExti_Callback );

    /* Edges on the pin of the same line number on the not selected port */
    gpioConfig.PortId   = IT_EXTI_GPIO_PORT;
    gpioConfig.PinId    = IT_EXTI_GPIO_PIN;
    gpioConfig.PinMode  = GPIO_PIN_MODE_INPUT;
    gpioConfig.PinPull  = GPIO_PIN_PULL_DOWN;
    gpioConfig.PinSpeed = GPIO_PIN_SPEED_LOW;
    TEST_ASSERT_EQUAL( GPIO_REQUEST_OK, Gpio_Init( &gpioConfig ) );

    ItExti_Set_PinPull( IT_EXTI_GPIO_PORT, GPIO_PIN_PULL_UP );
    ItExti_Wait_Callback( 1u );
    ItExti_Set_PinPull( IT_EXTI_GPIO_PORT, GPIO_PIN_PULL_DOWN );
    ItExti_Wait_Callback( 1u );
    TEST_ASSERT_EQUAL_UINT32( 0u, itExti_CallbackCnt );

    /* Edge on the selected port is detected */
    ItExti_Set_PinPull( IT_EXTI_OTHER_GPIO_PORT, GPIO_PIN_PULL_UP );
    ItExti_Wait_Callback( 1u );
    TEST_ASSERT_EQUAL_UINT32( 1u, itExti_CallbackCnt );
    TEST_ASSERT_EQUAL( EXTI_TRIGGER_EDGE_RAISING, itExti_EdgeLog[ 0u ] );
}


/**
 * \brief   Edge without callback is handled and its pending flag cleared.
 *
 * \details
 * 1. Initializes the line without callback and generates rising edge.
 * 2. Initializes the line again with callback (pull-down) and waits.
 * 3. Generates rising edge.
 *
 * \par Expected results
 * - No crash in step 1 (EXTI_NULL_PTR callback is not called).
 * - Step 2: callback not called - no pending edge from previous configuration.
 * - Step 3: callback called once.
 */
void It_Exti_Init_WithoutCallback_EdgeHandledWithoutCallback( void )
{
    /* Edge without callback - flag is cleared by the handler */
    ItExti_Init_Line( IT_EXTI_PORT, EXTI_TRIGGER_EDGE_RAISING, EXTI_PIN_PULL_DOWN, EXTI_NULL_PTR );
    ItExti_Set_PinPull( IT_EXTI_GPIO_PORT, GPIO_PIN_PULL_UP );
    ItExti_Wait_Callback( 1u );

    /* Re-initialization with callback - no pending edge from previous configuration */
    ItExti_Init_Line( IT_EXTI_PORT, EXTI_TRIGGER_EDGE_RAISING, EXTI_PIN_PULL_DOWN, ItExti_Callback );
    ItExti_Wait_Callback( 1u );
    TEST_ASSERT_EQUAL_UINT32( 0u, itExti_CallbackCnt );

    ItExti_Set_PinPull( IT_EXTI_GPIO_PORT, GPIO_PIN_PULL_UP );
    ItExti_Wait_Callback( 1u );
    TEST_ASSERT_EQUAL_UINT32( 1u, itExti_CallbackCnt );
}

/*---------------------------- Deinitialization ------------------------------*/

/**
 * \brief   Exti_Deinit() disables the line and returns the pin to analog mode.
 *
 * \details Initializes the line with both edges, deinitializes it, reads pin mode,
 *          then sets the pin as input again and generates rising and falling edge.
 *
 * \par Expected results
 * - Exti_Deinit() returns EXTI_REQUEST_OK, pin mode is analog.
 * - Edges after deinitialization do not call the callback.
 */
void It_Exti_Deinit_InitializedLine_EdgesIgnoredPinAnalog( void )
{
    exti_PeriphConfig_t extiConfig;
    gpio_PinMode_t      pinMode = GPIO_PIN_MODE_INPUT;

    ItExti_Init_Line( IT_EXTI_PORT, EXTI_TRIGGER_EDGE_BOTH, EXTI_PIN_PULL_DOWN, ItExti_Callback );

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Get_DefaultConfig( &extiConfig ) );
    extiConfig.ExtiPin  = IT_EXTI_PIN;
    extiConfig.ExtiPort = IT_EXTI_PORT;
    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Deinit( &extiConfig ) );

    TEST_ASSERT_EQUAL( GPIO_REQUEST_OK, Gpio_Get_PinMode( IT_EXTI_GPIO_PORT, IT_EXTI_GPIO_PIN, &pinMode ) );
    TEST_ASSERT_EQUAL( GPIO_PIN_MODE_ANALOG, pinMode );

    /* Input buffer enabled again, edges must not be reported */
    TEST_ASSERT_EQUAL( GPIO_REQUEST_OK, Gpio_Set_PinMode( IT_EXTI_GPIO_PORT, IT_EXTI_GPIO_PIN, GPIO_PIN_MODE_INPUT ) );
    ItExti_Set_PinPull( IT_EXTI_GPIO_PORT, GPIO_PIN_PULL_UP );
    ItExti_Wait_Callback( 1u );
    ItExti_Set_PinPull( IT_EXTI_GPIO_PORT, GPIO_PIN_PULL_DOWN );
    ItExti_Wait_Callback( 1u );

    TEST_ASSERT_EQUAL_UINT32( 0u, itExti_CallbackCnt );
}


/**
 * \brief   Exti_Deinit() of one line of a shared NVIC vector keeps the other line served.
 *
 * \details Initializes the tested line (rising edge, callback) and the other line of
 *          the same NVIC vector EXTI4_15 (without callback), deinitializes the other
 *          line, then generates rising edge on the tested line.
 *
 * \par Expected results
 * - Init and deinit of the other line return EXTI_REQUEST_OK.
 * - Callback of the tested line is called once with EXTI_TRIGGER_EDGE_RAISING (the
 *   shared vector stays enabled).
 */
void It_Exti_Deinit_OtherLineOfSharedVector_LineStillServed( void )
{
    exti_PeriphConfig_t extiConfig;

    ItExti_Init_Line( IT_EXTI_PORT, EXTI_TRIGGER_EDGE_RAISING, EXTI_PIN_PULL_DOWN, ItExti_Callback );

    /* Other line of the shared vector - enabled and disabled again */
    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Get_DefaultConfig( &extiConfig ) );
    extiConfig.ExtiPin         = IT_EXTI_SHARED_PIN;
    extiConfig.ExtiPort        = IT_EXTI_SHARED_PORT;
    extiConfig.ExtiPinPull     = EXTI_PIN_PULL_DOWN;
    extiConfig.ExtiTriggerEdge = EXTI_TRIGGER_EDGE_RAISING;
    extiConfig.ExtiCallback    = EXTI_NULL_PTR;
    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Init( &extiConfig ) );
    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Deinit( &extiConfig ) );

    ItExti_Set_PinPull( IT_EXTI_GPIO_PORT, GPIO_PIN_PULL_UP );
    ItExti_Wait_Callback( 1u );

    TEST_ASSERT_EQUAL_UINT32( 1u, itExti_CallbackCnt );
    TEST_ASSERT_EQUAL( EXTI_TRIGGER_EDGE_RAISING, itExti_EdgeLog[ 0u ] );
}


/**
 * \brief   Exti_Init() on target rejects invalid configurations.
 *
 * \details Calls Exti_Init() with EXTI_NULL_PTR configuration, invalid pin and priority
 *          0xFFFF (out of NVIC range).
 *
 * \par Expected results
 * - EXTI_REQUEST_ERROR is returned in all cases (priority rejected by NVIC module).
 */
void It_Exti_Init_InvalidConfig_ReturnsError( void )
{
    exti_PeriphConfig_t extiConfig;

    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Init( EXTI_NULL_PTR ) );

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Get_DefaultConfig( &extiConfig ) );
    extiConfig.ExtiPin = EXTI_PIN_CNT;
    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Init( &extiConfig ) );

    /* Priority out of range is rejected by NVIC module */
    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Get_DefaultConfig( &extiConfig ) );
    extiConfig.ExtiPin      = IT_EXTI_PIN;
    extiConfig.ExtiPort     = IT_EXTI_PORT;
    extiConfig.ExtiPriority = IT_EXTI_PRIO_INVALID;
    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Init( &extiConfig ) );
}

/*------------------------- Peripheral event lines ----------------------------*/

/**
 * \brief   Direct line 19 (RTC) is activated by its masks only.
 *
 * \details Reads the type of the RTC line, activates it with a trigger edge, then
 *          with interrupt and event mode without trigger edge, tries to clear and
 *          read its pending flags and deactivates it. The RTC itself is not
 *          enabled, the line does not assert.
 *
 * \par Expected results
 * - Exti_Get_LineType() reports EXTI_LINE_TYPE_DIRECT.
 * - Activation with a trigger edge: EXTI_REQUEST_ERROR (a direct line has no trigger).
 * - Activation without trigger edge and Exti_Set_LineInactive(): EXTI_REQUEST_OK.
 * - Exti_Set_LinePendingClear() and Exti_Get_LinePending(): EXTI_REQUEST_ERROR (no
 *   pending flag in the EXTI).
 */
void It_Exti_Set_LineActive_RtcDirectLine_MasksOnly( void )
{
    exti_LineConfig_t  lineConfig  = { .LineMode = EXTI_LINE_MODE_BOTH, .TriggerEdge = EXTI_TRIGGER_EDGE_RAISING };
    exti_LineType_t    lineType    = EXTI_LINE_TYPE_CONFIGURABLE;
    exti_TriggerEdge_t pendingEdge = EXTI_TRIGGER_EDGE_NONE;

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Get_LineType( EXTI_LINE_RTC, &lineType ) );
    TEST_ASSERT_EQUAL( EXTI_LINE_TYPE_DIRECT, lineType );

    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Set_LineActive( EXTI_LINE_RTC, &lineConfig ) );

    lineConfig.TriggerEdge = EXTI_TRIGGER_EDGE_NONE;
    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Set_LineActive( EXTI_LINE_RTC, &lineConfig ) );

    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Set_LinePendingClear( EXTI_LINE_RTC ) );
    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Get_LinePending( EXTI_LINE_RTC, &pendingEdge ) );

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Set_LineInactive( EXTI_LINE_RTC ) );
}


/**
 * \brief   Configurable line 34 (VDDIO2 monitor, STM32C071) has triggers and pending flags.
 *
 * \details Reads the type of the VDDIO2 monitor line, activates it with interrupt
 *          mode and rising edge, clears and reads its pending flags (second
 *          register group of the EXTI) and deactivates it. The VDDIO2 monitor is
 *          not enabled (PWR module), the line does not assert. Ignored on the
 *          devices without the line.
 *
 * \par Expected results
 * - Exti_Get_LineType() reports EXTI_LINE_TYPE_CONFIGURABLE.
 * - Activation, clearing of the pending flags and deactivation: EXTI_REQUEST_OK.
 * - Pending edge reads back EXTI_TRIGGER_EDGE_NONE.
 */
void It_Exti_Set_LineActive_Vddio2ConfigurableLine_NoPendingEdge( void )
{
#if defined(EXTI_IMR2_IM34)
    exti_LineConfig_t  lineConfig  = { .LineMode = EXTI_LINE_MODE_INTERRUPT, .TriggerEdge = EXTI_TRIGGER_EDGE_RAISING };
    exti_LineType_t    lineType    = EXTI_LINE_TYPE_DIRECT;
    exti_TriggerEdge_t pendingEdge = EXTI_TRIGGER_EDGE_BOTH;

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Get_LineType( EXTI_LINE_VDDIO2_VM, &lineType ) );
    TEST_ASSERT_EQUAL( EXTI_LINE_TYPE_CONFIGURABLE, lineType );

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Set_LineActive( EXTI_LINE_VDDIO2_VM, &lineConfig ) );
    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Set_LinePendingClear( EXTI_LINE_VDDIO2_VM ) );

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Get_LinePending( EXTI_LINE_VDDIO2_VM, &pendingEdge ) );
    TEST_ASSERT_EQUAL( EXTI_TRIGGER_EDGE_NONE, pendingEdge );

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Set_LineInactive( EXTI_LINE_VDDIO2_VM ) );
#else
    TEST_IGNORE_MESSAGE( "MCU without VDDIO2 monitor line (EXTI line 34)" );
#endif
}

/* ========================== LOCAL FUNCTIONS =============================== */

/**
 * \brief Initializes EXTI line IT_EXTI_PIN on required port and waits until pin level is settled.
 *
 * \param portId      [in]: EXTI port
 * \param triggerEdge [in]: Trigger edge(s)
 * \param pinPull     [in]: Pull resistor (initial pin level)
 * \param callback    [in]: Callback, can be EXTI_NULL_PTR
 */
static void ItExti_Init_Line( exti_PortId_t portId,
                              exti_TriggerEdge_t triggerEdge,
                              exti_PinPullCfg_t pinPull,
                              exti_ExtiIsrCallback_t *callback )
{
    exti_PeriphConfig_t extiConfig;

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Get_DefaultConfig( &extiConfig ) );
    extiConfig.ExtiPin         = IT_EXTI_PIN;
    extiConfig.ExtiPort        = portId;
    extiConfig.ExtiPinPull     = pinPull;
    extiConfig.ExtiTriggerEdge = triggerEdge;
    extiConfig.ExtiCallback    = callback;

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Init( &extiConfig ) );

    /* Edge caused by the pin configuration itself is not part of the tests */
    ItExti_Wait_Callback( IT_EXTI_EDGE_LOG_SIZE );
    itExti_CallbackCnt = 0u;
}


/**
 * \brief Changes pin level by pull resistor (pin is input).
 *
 * \param portId  [in]: GPIO port of the pin with IT_EXTI_GPIO_PIN number
 * \param pinPull [in]: Pull resistor
 */
static void ItExti_Set_PinPull( gpio_PortId_t portId, gpio_PinPullCfg_t pinPull )
{
    TEST_ASSERT_EQUAL( GPIO_REQUEST_OK, Gpio_Set_PinPull( portId, IT_EXTI_GPIO_PIN, pinPull ) );
}


/**
 * \brief Waits until callback is called required count of times or timeout
 *        elapses (also used as settling time of pin level).
 *
 * \param expectedCnt [in]: Required count of callback calls
 */
static void ItExti_Wait_Callback( uint32_t expectedCnt )
{
    for( volatile uint32_t loopIdx = 0u;
         ( IT_EXTI_WAIT_LOOPS > loopIdx ) &&
         ( expectedCnt > itExti_CallbackCnt );
         loopIdx++ )
    {
        /* Busy wait */
    }

    for( volatile uint32_t loopIdx = 0u; IT_EXTI_SETTLE_LOOPS > loopIdx; loopIdx++ )
    {
        /* Settling of pin level, no further edge expected */
    }
}


/**
 * \brief Callback - records reported edges.
 *
 * \param triggerEdge [in]: Detected edge
 */
static void ItExti_Callback( exti_TriggerEdge_t triggerEdge )
{
    if( IT_EXTI_EDGE_LOG_SIZE > itExti_CallbackCnt )
    {
        itExti_EdgeLog[ itExti_CallbackCnt ] = triggerEdge;
    }
    else
    {
        /* Log is full */
    }

    itExti_CallbackCnt++;
}

/**
 * \author Mr.Nobody
 * \file Test_Exti.c
 * \ingroup Exti
 * \brief Unit tests of External Interrupt (EXTI) module - STM32C0.
 *
 * Exti.c is compiled unchanged with real LL drivers. EXTI registers are emulated
 * by RegMem, GPIO and NVIC modules are mocked by CMock. ISR registered in NVIC
 * for a vector (EXTI0_1, EXTI2_3, EXTI4_15) is captured by stub for every pin
 * of the vector and called directly to test interrupt handling.
 *
 * \note Pending registers (RPR1 / FPR1) are write-1-to-clear on HW. Emulated
 *       registers keep written value, tests check that the line bit was written.
 * \note The only configurable peripheral event line of STM32C0 is line 34
 *       (VDDIO2 monitor, register group 32 .. 63, STM32C071) - tests of
 *       configurable peripheral lines are ignored on the other devices.
 */

/* ============================= INCLUDES =================================== */
#include "unity.h"                          /* Unity testing framework        */
#include "RegMem.h"                         /* Register memory emulation      */
#include "Exti_Port.h"                      /* Module under test              */
#include "MockGpio_Port.h"                  /* GPIO module mock               */
#include "MockNvic_Port.h"                  /* NVIC module mock               */
#include "Stm32_exti.h"                     /* EXTI registers definition      */
/* ============================= TYPEDEFS =================================== */

/* ======================= FORWARD DECLARATIONS ============================= */

static nvic_RequestState_t  Ut_Exti_NvicSetHandlerStub  ( nvic_PeriphIrqList_t     irqId,
                                                          const nvic_IsrCallback_t irqHandler,
                                                          int                      callCnt );
static void                 Ut_Exti_UserCallback        ( exti_TriggerEdge_t edge );
static exti_PeriphConfig_t  Ut_Exti_Get_Config          ( exti_PinId_t pinId, exti_TriggerEdge_t edge );
static void                 Ut_Exti_Expect_Init         ( exti_PinId_t      pinId,
                                                          gpio_PortId_t     gpioPort,
                                                          gpio_PinPullCfg_t pull,
                                                          gpio_PinSpeed_t   speed,
                                                          exti_IrqPrio_t    prio );
static nvic_PeriphIrqList_t Ut_Exti_Get_PinIrq          ( uint32_t pinId );

/* ========================= SYMBOLIC CONSTANTS ============================= */

/** Priority used by test configurations (2 priority bits on Cortex-M0+) */
#define UT_EXTI_PRIO                        ( 2u )

/** Default priority of Exti_Get_DefaultConfig */
#define UT_EXTI_DEFAULT_PRIO                ( 3u )

/** Maximum count of recorded callback calls */
#define UT_EXTI_CALLBACK_REC_CNT            ( 4u )

/** Width of EXTI source field in EXTICR register (8-bit per line on STM32C0) */
#define UT_EXTI_EXTICR_FIELD_WIDTH          ( 8u )

/** Last pin of vector EXTI0_1 */
#define UT_EXTI_VECTOR_0_1_LAST_PIN         ( 1u )

/** Last pin of vector EXTI2_3 */
#define UT_EXTI_VECTOR_2_3_LAST_PIN         ( 3u )

#if defined(EXTI_IMR2_IM34)
/** Configurable peripheral event line of the device (VDDIO2 monitor, line 34) */
#define UT_EXTI_CFG_LINE                    ( EXTI_LINE_VDDIO2_VM )

/** Bit of the configurable line in the registers of group 32 .. 63 */
#define UT_EXTI_CFG_MASK                    ( LL_EXTI_LINE_34 )
#endif /* EXTI_IMR2_IM34 */

/** Count of lines configured by one EXTICR register */
#define UT_EXTI_EXTICR_LINES                ( 4u )

/* ============================== MACROS ==================================== */

/** EXTI line bit mask */
#define UT_EXTI_LINE_MASK( pin )            ( 1u << (uint32_t)( pin ) )

/* ========================== LOCAL VARIABLES =============================== */

/** ISR registered in NVIC for the vector of every EXTI line */
static nvic_IsrCallback_t   utExti_LineIsr[ EXTI_PIN_CNT ];

/** IRQ identification passed to Nvic_Set_PeriphIrq_Handler */
static nvic_PeriphIrqList_t utExti_LastHandlerIrq;

/** Edges reported to user callback, in order of calls */
static exti_TriggerEdge_t   utExti_CallbackEdge[ UT_EXTI_CALLBACK_REC_CNT ];

/** Count of user callback calls */
static uint32_t             utExti_CallbackCnt;

/* ============================ TEST FIXTURE ================================ */

void setUp( void )
{
    TEST_ASSERT_EQUAL( REGMEM_REQUEST_OK, RegMem_Reset() );

    for( uint32_t pinId = 0u; EXTI_PIN_CNT > pinId; pinId++ )
    {
        utExti_LineIsr[ pinId ] = EXTI_NULL_PTR;
    }

    utExti_LastHandlerIrq = NVIC_PERIPH_IRQ_SIZE;
    utExti_CallbackCnt    = 0u;

    Nvic_Set_PeriphIrq_Handler_Stub( Ut_Exti_NvicSetHandlerStub );
}


void tearDown( void )
{
    /* Mocks are verified by generated runner */
}

/* ========================== MODULE VERSION ================================ */

/**
 * \brief   Exti_Get_ModuleVersion() returns version of the module.
 *
 * \details Reads the module version structure.
 *
 * \par Expected results
 * - Version is 1.1.0 (Major 1, Minor 1, Patch 0).
 */
void Ut_Exti_Get_ModuleVersion_ReturnsVersion( void )
{
    exti_ModuleVersion_t version = Exti_Get_ModuleVersion();

    TEST_ASSERT_EQUAL_UINT8( 1u, version.Major );
    TEST_ASSERT_EQUAL_UINT8( 1u, version.Minor );
    TEST_ASSERT_EQUAL_UINT8( 0u, version.Patch );
}

/* =========================== DEFAULT CONFIG =============================== */

/**
 * \brief   Exti_Get_DefaultConfig() fills default line configuration.
 *
 * \details Reads default configuration into local structure.
 *
 * \par Expected results
 * - EXTI_REQUEST_OK is returned.
 * - Pin 0, port A, no pull, low speed, priority 3, falling edge, no callback.
 */
void Ut_Exti_Get_DefaultConfig_ReturnsDefaults( void )
{
    exti_PeriphConfig_t config;

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Get_DefaultConfig( &config ) );

    TEST_ASSERT_EQUAL( EXTI_PIN_0,                config.ExtiPin );
    TEST_ASSERT_EQUAL( EXTI_PORT_A,               config.ExtiPort );
    TEST_ASSERT_EQUAL( EXTI_PIN_PULL_NONE,        config.ExtiPinPull );
    TEST_ASSERT_EQUAL( EXTI_PIN_SPEED_LOW,        config.ExtiPinSpeed );
    TEST_ASSERT_EQUAL( UT_EXTI_DEFAULT_PRIO,      config.ExtiPriority );
    TEST_ASSERT_EQUAL( EXTI_TRIGGER_EDGE_FALLING, config.ExtiTriggerEdge );
    TEST_ASSERT_NULL( config.ExtiCallback );
}


/**
 * \brief   Exti_Get_DefaultConfig() rejects EXTI_NULL_PTR pointer.
 *
 * \details Calls Exti_Get_DefaultConfig() with EXTI_NULL_PTR pointer.
 *
 * \par Expected results
 * - EXTI_REQUEST_ERROR is returned.
 */
void Ut_Exti_Get_DefaultConfig_NullPtr_ReturnsError( void )
{
    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Get_DefaultConfig( EXTI_NULL_PTR ) );
}

/* ============================ INITIALIZATION ============================== */

/**
 * \brief   Exti_Init() rejects EXTI_NULL_PTR configuration.
 *
 * \details Calls Exti_Init() with EXTI_NULL_PTR pointer.
 *
 * \par Expected results
 * - EXTI_REQUEST_ERROR is returned.
 * - GPIO and NVIC are not called (strict mocks without expectations).
 */
void Ut_Exti_Init_NullConfig_ReturnsErrorWithoutAccess( void )
{
    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Init( EXTI_NULL_PTR ) );
}


/**
 * \brief   Exti_Init() rejects configuration with value out of range.
 *
 * \details Calls Exti_Init() with valid configuration of line 5 where one item
 *          is invalid: pin, port, pull, speed and trigger edge.
 *
 * \par Expected results
 * - EXTI_REQUEST_ERROR is returned in all cases.
 * - GPIO and NVIC are not called, interrupt mask IMR1 is not written.
 */
void Ut_Exti_Init_InvalidConfig_ReturnsErrorWithoutAccess( void )
{
    exti_PeriphConfig_t config = Ut_Exti_Get_Config( EXTI_PIN_5, EXTI_TRIGGER_EDGE_FALLING );

    config.ExtiPin = EXTI_PIN_CNT;
    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Init( &config ) );

    config = Ut_Exti_Get_Config( EXTI_PIN_5, EXTI_TRIGGER_EDGE_FALLING );
    config.ExtiPort = EXTI_PORT_CNT;
    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Init( &config ) );

    config = Ut_Exti_Get_Config( EXTI_PIN_5, EXTI_TRIGGER_EDGE_FALLING );
    config.ExtiPinPull = (exti_PinPullCfg_t)( EXTI_PIN_PULL_DOWN + 1u );
    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Init( &config ) );

    config = Ut_Exti_Get_Config( EXTI_PIN_5, EXTI_TRIGGER_EDGE_FALLING );
    config.ExtiPinSpeed = (exti_PinSpeed_t)( EXTI_PIN_SPEED_VERY_HIGH + 1u );
    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Init( &config ) );

    config = Ut_Exti_Get_Config( EXTI_PIN_5, EXTI_TRIGGER_EDGE_FALLING );
    config.ExtiTriggerEdge = (exti_TriggerEdge_t)( EXTI_TRIGGER_EDGE_BOTH + 1u );
    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Init( &config ) );

    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->IMR1 );
}


/**
 * \brief   Exti_Init() configures EXTI line with falling edge trigger.
 *
 * \details Initializes line 5 on port C (pull-up, high speed, priority 7, falling
 *          edge). GPIO input initialization and NVIC priority / activation are
 *          expected, ISR registration is captured by stub.
 *
 * \par Expected results
 * - EXTI_REQUEST_OK is returned.
 * - FTSR1 = line 5 bit, RTSR1 = 0, IMR1 = line 5 bit.
 * - EXTICR source of line 5 = port C (8-bit field of the line).
 * - Pending flags RPR1 / FPR1 of line 5 are cleared (bit written).
 * - ISR is registered for NVIC_PERIPH_IRQ_EXTI4_15.
 */
void Ut_Exti_Init_FallingEdge_ConfiguresLine( void )
{
    exti_PeriphConfig_t config = Ut_Exti_Get_Config( EXTI_PIN_5, EXTI_TRIGGER_EDGE_FALLING );

    Ut_Exti_Expect_Init( EXTI_PIN_5, GPIO_PORT_C, GPIO_PIN_PULL_UP, GPIO_PIN_SPEED_HIGH, UT_EXTI_PRIO );

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Init( &config ) );

    TEST_ASSERT_EQUAL_HEX32( UT_EXTI_LINE_MASK( EXTI_PIN_5 ), EXTI->FTSR1 );
    TEST_ASSERT_EQUAL_HEX32( 0u,                              EXTI->RTSR1 );
    TEST_ASSERT_EQUAL_HEX32( UT_EXTI_LINE_MASK( EXTI_PIN_5 ), EXTI->IMR1 );
    TEST_ASSERT_EQUAL( LL_EXTI_CONFIG_PORTC, LL_EXTI_GetEXTISource( LL_EXTI_CONFIG_LINE5 ) );
    TEST_ASSERT_EQUAL_HEX32( LL_EXTI_CONFIG_PORTC << ( UT_EXTI_EXTICR_FIELD_WIDTH * ( EXTI_PIN_5 % UT_EXTI_EXTICR_LINES ) ),
                             EXTI->EXTICR[ EXTI_PIN_5 / UT_EXTI_EXTICR_LINES ] );

    /* Pending flags of previous configuration cleared */
    TEST_ASSERT_EQUAL_HEX32( UT_EXTI_LINE_MASK( EXTI_PIN_5 ), EXTI->RPR1 );
    TEST_ASSERT_EQUAL_HEX32( UT_EXTI_LINE_MASK( EXTI_PIN_5 ), EXTI->FPR1 );

    TEST_ASSERT_EQUAL( NVIC_PERIPH_IRQ_EXTI4_15, utExti_LastHandlerIrq );
    TEST_ASSERT_NOT_NULL( utExti_LineIsr[ EXTI_PIN_5 ] );
}


/**
 * \brief   Exti_Init() with rising edge enables only rising trigger.
 *
 * \details Initializes line 5 with rising edge.
 *
 * \par Expected results
 * - EXTI_REQUEST_OK, FTSR1 = 0, RTSR1 = line 5 bit.
 */
void Ut_Exti_Init_RisingEdge_ConfiguresRisingTriggerOnly( void )
{
    exti_PeriphConfig_t config = Ut_Exti_Get_Config( EXTI_PIN_5, EXTI_TRIGGER_EDGE_RAISING );

    Ut_Exti_Expect_Init( EXTI_PIN_5, GPIO_PORT_C, GPIO_PIN_PULL_UP, GPIO_PIN_SPEED_HIGH, UT_EXTI_PRIO );

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Init( &config ) );

    TEST_ASSERT_EQUAL_HEX32( 0u,                              EXTI->FTSR1 );
    TEST_ASSERT_EQUAL_HEX32( UT_EXTI_LINE_MASK( EXTI_PIN_5 ), EXTI->RTSR1 );
}


/**
 * \brief   Exti_Init() with both edges enables rising and falling trigger.
 *
 * \details Initializes line 5 with both edges.
 *
 * \par Expected results
 * - EXTI_REQUEST_OK, FTSR1 = RTSR1 = line 5 bit.
 */
void Ut_Exti_Init_BothEdges_ConfiguresBothTriggers( void )
{
    exti_PeriphConfig_t config = Ut_Exti_Get_Config( EXTI_PIN_5, EXTI_TRIGGER_EDGE_BOTH );

    Ut_Exti_Expect_Init( EXTI_PIN_5, GPIO_PORT_C, GPIO_PIN_PULL_UP, GPIO_PIN_SPEED_HIGH, UT_EXTI_PRIO );

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Init( &config ) );

    TEST_ASSERT_EQUAL_HEX32( UT_EXTI_LINE_MASK( EXTI_PIN_5 ), EXTI->FTSR1 );
    TEST_ASSERT_EQUAL_HEX32( UT_EXTI_LINE_MASK( EXTI_PIN_5 ), EXTI->RTSR1 );
}


/**
 * \brief   Exti_Init() removes trigger of previous configuration of the line.
 *
 * \details Presets rising trigger of lines 5 and 6, then initializes line 5 with
 *          falling edge.
 *
 * \par Expected results
 * - EXTI_REQUEST_OK.
 * - RTSR1 contains only line 6 bit (other lines untouched).
 */
void Ut_Exti_Init_Reconfiguration_RemovesPreviousTrigger( void )
{
    exti_PeriphConfig_t config = Ut_Exti_Get_Config( EXTI_PIN_5, EXTI_TRIGGER_EDGE_FALLING );

    EXTI->RTSR1 = UT_EXTI_LINE_MASK( EXTI_PIN_5 ) | UT_EXTI_LINE_MASK( EXTI_PIN_6 );  /* Previous config */

    Ut_Exti_Expect_Init( EXTI_PIN_5, GPIO_PORT_C, GPIO_PIN_PULL_UP, GPIO_PIN_SPEED_HIGH, UT_EXTI_PRIO );

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Init( &config ) );

    /* Only own line changed */
    TEST_ASSERT_EQUAL_HEX32( UT_EXTI_LINE_MASK( EXTI_PIN_6 ), EXTI->RTSR1 );
}


/**
 * \brief   Exti_Init() maps pull and speed configuration to GPIO.
 *
 * \details Initializes line 0 on port A with pull-down and very high speed.
 *
 * \par Expected results
 * - Gpio_Init() is called with PA0, input mode, pull-down, very high speed.
 * - EXTI_REQUEST_OK is returned.
 */
void Ut_Exti_Init_PullAndSpeedMapping_PassedToGpio( void )
{
    exti_PeriphConfig_t config = Ut_Exti_Get_Config( EXTI_PIN_0, EXTI_TRIGGER_EDGE_FALLING );

    config.ExtiPort     = EXTI_PORT_A;
    config.ExtiPinPull  = EXTI_PIN_PULL_DOWN;
    config.ExtiPinSpeed = EXTI_PIN_SPEED_VERY_HIGH;

    Ut_Exti_Expect_Init( EXTI_PIN_0, GPIO_PORT_A, GPIO_PIN_PULL_DOWN, GPIO_PIN_SPEED_VERY_HIGH, UT_EXTI_PRIO );

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Init( &config ) );
}


/**
 * \brief   Exti_Init() uses own NVIC IRQ, line bit and EXTICR field for every line.
 *
 * \details For every line 0 - 15: registers are reset and the line is initialized
 *          on port C.
 *
 * \par Expected results
 * - EXTI_REQUEST_OK for every line.
 * - ISR registered for the vector of the line (EXTI0_1, EXTI2_3, EXTI4_15).
 * - IMR1 contains only the line bit, EXTICR field of the line selects port C.
 */
void Ut_Exti_Init_AllLines_UseOwnNvicIrqAndLineBit( void )
{
    for( uint32_t pinId = 0u; EXTI_PIN_CNT > pinId; pinId++ )
    {
        exti_PeriphConfig_t config = Ut_Exti_Get_Config( (exti_PinId_t)pinId, EXTI_TRIGGER_EDGE_FALLING );
        const nvic_PeriphIrqList_t irqId  = Ut_Exti_Get_PinIrq( pinId );

        TEST_ASSERT_EQUAL( REGMEM_REQUEST_OK, RegMem_Reset() );

        Ut_Exti_Expect_Init( (exti_PinId_t)pinId, GPIO_PORT_C, GPIO_PIN_PULL_UP, GPIO_PIN_SPEED_HIGH, UT_EXTI_PRIO );

        TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Init( &config ) );

        TEST_ASSERT_EQUAL( irqId, utExti_LastHandlerIrq );
        TEST_ASSERT_EQUAL_HEX32( UT_EXTI_LINE_MASK( pinId ), EXTI->IMR1 );
        TEST_ASSERT_EQUAL_HEX32( LL_EXTI_CONFIG_PORTC << ( UT_EXTI_EXTICR_FIELD_WIDTH * ( pinId % UT_EXTI_EXTICR_LINES ) ),
                                 EXTI->EXTICR[ pinId / UT_EXTI_EXTICR_LINES ] );
    }
}


/**
 * \brief   Exti_Init() stops on GPIO initialization error.
 *
 * \details Gpio_Init() mock returns error, line 5 is initialized.
 *
 * \par Expected results
 * - EXTI_REQUEST_ERROR is returned.
 * - IMR1 and FTSR1 are not written, no ISR registered, NVIC not called.
 */
void Ut_Exti_Init_GpioError_ReturnsErrorWithoutLineConfig( void )
{
    exti_PeriphConfig_t config = Ut_Exti_Get_Config( EXTI_PIN_5, EXTI_TRIGGER_EDGE_FALLING );

    Gpio_Init_ExpectAnyArgsAndReturn( GPIO_REQUEST_ERROR );

    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Init( &config ) );

    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->IMR1 );
    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->FTSR1 );
    TEST_ASSERT_NULL( utExti_LineIsr[ EXTI_PIN_5 ] );
}


/**
 * \brief   Exti_Init() stops on NVIC priority error.
 *
 * \details Gpio_Init() succeeds, Nvic_Set_PeriphIrq_Prio() returns error.
 *
 * \par Expected results
 * - EXTI_REQUEST_ERROR is returned.
 * - No ISR registered, IRQ is not activated (no further NVIC call expected).
 */
void Ut_Exti_Init_NvicPrioError_ReturnsErrorWithoutIrqActivation( void )
{
    exti_PeriphConfig_t config = Ut_Exti_Get_Config( EXTI_PIN_5, EXTI_TRIGGER_EDGE_FALLING );

    Gpio_Init_ExpectAnyArgsAndReturn( GPIO_REQUEST_OK );
    Nvic_Set_PeriphIrq_Prio_ExpectAndReturn( NVIC_PERIPH_IRQ_EXTI4_15, UT_EXTI_PRIO, NVIC_REQUEST_ERROR );

    /* No handler registration, no Nvic_Set_PeriphIrq_Active expected */
    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Init( &config ) );
    TEST_ASSERT_NULL( utExti_LineIsr[ EXTI_PIN_5 ] );
}

/* ============================ INTERRUPT HANDLING ========================== */

/**
 * \brief   Line ISR reports rising edge.
 *
 * \details Initializes line 5 with both edges, presets rising pending flag of
 *          line 5 and calls captured ISR.
 *
 * \par Expected results
 * - User callback called once with EXTI_TRIGGER_EDGE_RAISING.
 * - Falling pending register FPR1 is not written.
 */
void Ut_Exti_Isr_RisingFlag_CallsCallbackWithRisingEdge( void )
{
    exti_PeriphConfig_t config = Ut_Exti_Get_Config( EXTI_PIN_5, EXTI_TRIGGER_EDGE_BOTH );

    Ut_Exti_Expect_Init( EXTI_PIN_5, GPIO_PORT_C, GPIO_PIN_PULL_UP, GPIO_PIN_SPEED_HIGH, UT_EXTI_PRIO );
    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Init( &config ) );

    EXTI->RPR1 = UT_EXTI_LINE_MASK( EXTI_PIN_5 );
    EXTI->FPR1 = 0u;

    utExti_LineIsr[ EXTI_PIN_5 ]();

    TEST_ASSERT_EQUAL_UINT32( 1u, utExti_CallbackCnt );
    TEST_ASSERT_EQUAL( EXTI_TRIGGER_EDGE_RAISING, utExti_CallbackEdge[ 0 ] );
    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->FPR1 );  /* Falling flag not touched */
}


/**
 * \brief   Line ISR reports both pending edges.
 *
 * \details Initializes line 5 with both edges, presets rising and falling pending
 *          flags of line 5 and calls captured ISR.
 *
 * \par Expected results
 * - User callback called twice - rising edge first, then falling edge.
 */
void Ut_Exti_Isr_BothFlags_CallsCallbackForBothEdges( void )
{
    exti_PeriphConfig_t config = Ut_Exti_Get_Config( EXTI_PIN_5, EXTI_TRIGGER_EDGE_BOTH );

    Ut_Exti_Expect_Init( EXTI_PIN_5, GPIO_PORT_C, GPIO_PIN_PULL_UP, GPIO_PIN_SPEED_HIGH, UT_EXTI_PRIO );
    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Init( &config ) );

    EXTI->RPR1 = UT_EXTI_LINE_MASK( EXTI_PIN_5 );
    EXTI->FPR1 = UT_EXTI_LINE_MASK( EXTI_PIN_5 );

    utExti_LineIsr[ EXTI_PIN_5 ]();

    TEST_ASSERT_EQUAL_UINT32( 2u, utExti_CallbackCnt );
    TEST_ASSERT_EQUAL( EXTI_TRIGGER_EDGE_RAISING, utExti_CallbackEdge[ 0 ] );
    TEST_ASSERT_EQUAL( EXTI_TRIGGER_EDGE_FALLING, utExti_CallbackEdge[ 1 ] );
}


/**
 * \brief   Vector ISR ignores pending flags of lines of other vectors.
 *
 * \details Initializes line 5 (vector EXTI4_15), presets rising flag of line 2
 *          (EXTI2_3) and falling flag of line 0 (EXTI0_1) and calls ISR of line 5.
 *
 * \par Expected results
 * - User callback is not called.
 * - RPR1 keeps flag of line 2 (not cleared by vector EXTI4_15).
 */
void Ut_Exti_Isr_OtherVectorFlag_DoesNotCallCallback( void )
{
    exti_PeriphConfig_t config = Ut_Exti_Get_Config( EXTI_PIN_5, EXTI_TRIGGER_EDGE_BOTH );

    Ut_Exti_Expect_Init( EXTI_PIN_5, GPIO_PORT_C, GPIO_PIN_PULL_UP, GPIO_PIN_SPEED_HIGH, UT_EXTI_PRIO );
    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Init( &config ) );

    EXTI->RPR1 = UT_EXTI_LINE_MASK( EXTI_PIN_2 );
    EXTI->FPR1 = UT_EXTI_LINE_MASK( EXTI_PIN_0 );

    utExti_LineIsr[ EXTI_PIN_5 ]();

    TEST_ASSERT_EQUAL_UINT32( 0u, utExti_CallbackCnt );
    TEST_ASSERT_EQUAL_HEX32( UT_EXTI_LINE_MASK( EXTI_PIN_2 ), EXTI->RPR1 );  /* Not cleared by EXTI4_15 */
    TEST_ASSERT_EQUAL_HEX32( UT_EXTI_LINE_MASK( EXTI_PIN_0 ), EXTI->FPR1 );
}


/**
 * \brief   Shared vector ISR serves every line of the vector.
 *
 * \details Initializes lines 4 and 9 (vector EXTI4_15), presets rising flag of
 *          line 9 and calls the ISR registered for line 4.
 *
 * \par Expected results
 * - User callback is called once with rising edge (line 9 served by EXTI4_15).
 */
void Ut_Exti_Isr_SharedVector_ServesOtherLineOfVector( void )
{
    exti_PeriphConfig_t config4 = Ut_Exti_Get_Config( EXTI_PIN_4, EXTI_TRIGGER_EDGE_BOTH );
    exti_PeriphConfig_t config9 = Ut_Exti_Get_Config( EXTI_PIN_9, EXTI_TRIGGER_EDGE_BOTH );

    Ut_Exti_Expect_Init( EXTI_PIN_4, GPIO_PORT_C, GPIO_PIN_PULL_UP, GPIO_PIN_SPEED_HIGH, UT_EXTI_PRIO );
    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Init( &config4 ) );
    Ut_Exti_Expect_Init( EXTI_PIN_9, GPIO_PORT_C, GPIO_PIN_PULL_UP, GPIO_PIN_SPEED_HIGH, UT_EXTI_PRIO );
    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Init( &config9 ) );

    EXTI->RPR1 = UT_EXTI_LINE_MASK( EXTI_PIN_9 );
    EXTI->FPR1 = 0u;

    utExti_LineIsr[ EXTI_PIN_4 ]();

    TEST_ASSERT_EQUAL_UINT32( 1u, utExti_CallbackCnt );
    TEST_ASSERT_EQUAL( EXTI_TRIGGER_EDGE_RAISING, utExti_CallbackEdge[ 0 ] );
    TEST_ASSERT_EQUAL_HEX32( UT_EXTI_LINE_MASK( EXTI_PIN_9 ), EXTI->RPR1 );
}


/**
 * \brief   Line ISR without user callback only clears pending flag.
 *
 * \details Initializes line 5 without callback, presets falling flags of lines 5
 *          and 2 and calls ISR of line 5.
 *
 * \par Expected results
 * - No callback call (no EXTI_NULL_PTR pointer call).
 * - FPR1 is written with line 5 bit only (write-1-to-clear of own line).
 */
void Ut_Exti_Isr_NoCallback_ClearsFlagWithoutCall( void )
{
    exti_PeriphConfig_t config = Ut_Exti_Get_Config( EXTI_PIN_5, EXTI_TRIGGER_EDGE_FALLING );

    config.ExtiCallback = EXTI_NULL_PTR;

    Ut_Exti_Expect_Init( EXTI_PIN_5, GPIO_PORT_C, GPIO_PIN_PULL_UP, GPIO_PIN_SPEED_HIGH, UT_EXTI_PRIO );
    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Init( &config ) );

    EXTI->RPR1 = 0u;
    EXTI->FPR1 = UT_EXTI_LINE_MASK( EXTI_PIN_5 ) | UT_EXTI_LINE_MASK( EXTI_PIN_2 );

    utExti_LineIsr[ EXTI_PIN_5 ]();

    TEST_ASSERT_EQUAL_UINT32( 0u, utExti_CallbackCnt );
    TEST_ASSERT_EQUAL_HEX32( UT_EXTI_LINE_MASK( EXTI_PIN_5 ), EXTI->FPR1 );  /* Write-1-to-clear of own line */
}

/**
 * \brief   ISR of every EXTI line reports the edge of its own line.
 *
 * \details For every line 0 - 15: registers are reset, the line is initialized on
 *          port C with both edges, rising pending flag of the line and falling
 *          pending flag of the next line are preset and the ISR registered for
 *          the line is called.
 *
 * \par Expected results
 * - User callback called once with EXTI_TRIGGER_EDGE_RAISING for every line
 *   (the flag of the next line is ignored).
 * - RPR1 keeps only the bit of the line (write-1-to-clear of own line).
 */
void Ut_Exti_Isr_AllLines_CallbackWithOwnLineEdge( void )
{
    for( uint32_t pinId = 0u; EXTI_PIN_CNT > pinId; pinId++ )
    {
        exti_PeriphConfig_t config   = Ut_Exti_Get_Config( (exti_PinId_t)pinId, EXTI_TRIGGER_EDGE_BOTH );
        const uint32_t      nextLine = ( pinId + 1u ) % EXTI_PIN_CNT;

        TEST_ASSERT_EQUAL( REGMEM_REQUEST_OK, RegMem_Reset() );
        utExti_CallbackCnt = 0u;

        Ut_Exti_Expect_Init( (exti_PinId_t)pinId, GPIO_PORT_C, GPIO_PIN_PULL_UP, GPIO_PIN_SPEED_HIGH, UT_EXTI_PRIO );
        TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Init( &config ) );

        EXTI->RPR1 = UT_EXTI_LINE_MASK( pinId );
        EXTI->FPR1 = UT_EXTI_LINE_MASK( nextLine );

        TEST_ASSERT_NOT_NULL( utExti_LineIsr[ pinId ] );
        utExti_LineIsr[ pinId ]();

        TEST_ASSERT_EQUAL_UINT32( 1u, utExti_CallbackCnt );
        TEST_ASSERT_EQUAL( EXTI_TRIGGER_EDGE_RAISING, utExti_CallbackEdge[ 0 ] );
        TEST_ASSERT_EQUAL_HEX32( UT_EXTI_LINE_MASK( pinId ), EXTI->RPR1 );
    }
}

/* =========================== DEINITIALIZATION ============================= */

/**
 * \brief   Exti_Deinit() disables the line and returns the pin to analog mode.
 *
 * \details Presets enabled line 5 (and line 1) with both triggers, deinitializes
 *          line 5 on port C.
 *
 * \par Expected results
 * - NVIC vector EXTI4_15 is deactivated (no other line of the vector enabled), Gpio_Init() called for PC5 analog, no pull,
 *   low speed.
 * - EXTI_REQUEST_OK, IMR1 keeps only line 1, RTSR1 = FTSR1 = 0.
 */
void Ut_Exti_Deinit_DisablesLineAndSetsPinAnalog( void )
{
    exti_PeriphConfig_t config         = Ut_Exti_Get_Config( EXTI_PIN_5, EXTI_TRIGGER_EDGE_BOTH );
    gpio_Config_t       expectedGpio   = { 0 };

    expectedGpio.PortId   = GPIO_PORT_C;
    expectedGpio.PinId    = GPIO_PIN_ID_5;
    expectedGpio.PinMode  = GPIO_PIN_MODE_ANALOG;
    expectedGpio.PinPull  = GPIO_PIN_PULL_NONE;
    expectedGpio.PinSpeed = GPIO_PIN_SPEED_LOW;

    EXTI->IMR1  = UT_EXTI_LINE_MASK( EXTI_PIN_5 ) | UT_EXTI_LINE_MASK( EXTI_PIN_1 );
    EXTI->RTSR1 = UT_EXTI_LINE_MASK( EXTI_PIN_5 );
    EXTI->FTSR1 = UT_EXTI_LINE_MASK( EXTI_PIN_5 );

    Nvic_Set_PeriphIrq_Inactive_ExpectAndReturn( NVIC_PERIPH_IRQ_EXTI4_15, NVIC_REQUEST_OK );
    Gpio_Init_ExpectAndReturn( &expectedGpio, GPIO_REQUEST_OK );

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Deinit( &config ) );

    TEST_ASSERT_EQUAL_HEX32( UT_EXTI_LINE_MASK( EXTI_PIN_1 ), EXTI->IMR1 );
    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->RTSR1 );
    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->FTSR1 );
}


/**
 * \brief   Exti_Deinit() removes user callback of the line.
 *
 * \details Initializes line 5, deinitializes it, then presets rising pending flag
 *          and calls ISR (late interrupt).
 *
 * \par Expected results
 * - EXTI_REQUEST_OK from deinitialization.
 * - User callback is not called by the late interrupt.
 */
void Ut_Exti_Deinit_RemovesCallback( void )
{
    exti_PeriphConfig_t config = Ut_Exti_Get_Config( EXTI_PIN_5, EXTI_TRIGGER_EDGE_BOTH );

    Ut_Exti_Expect_Init( EXTI_PIN_5, GPIO_PORT_C, GPIO_PIN_PULL_UP, GPIO_PIN_SPEED_HIGH, UT_EXTI_PRIO );
    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Init( &config ) );

    Nvic_Set_PeriphIrq_Inactive_ExpectAndReturn( NVIC_PERIPH_IRQ_EXTI4_15, NVIC_REQUEST_OK );
    Gpio_Init_ExpectAnyArgsAndReturn( GPIO_REQUEST_OK );
    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Deinit( &config ) );

    EXTI->RPR1 = UT_EXTI_LINE_MASK( EXTI_PIN_5 );

    utExti_LineIsr[ EXTI_PIN_5 ]();     /* Late interrupt */

    TEST_ASSERT_EQUAL_UINT32( 0u, utExti_CallbackCnt );
}


/**
 * \brief   Exti_Deinit() keeps the shared NVIC vector active for other lines.
 *
 * \details Presets enabled lines 5 and 6 (both vector EXTI4_15), deinitializes
 *          line 5.
 *
 * \par Expected results
 * - EXTI_REQUEST_OK, Nvic_Set_PeriphIrq_Inactive() is not called (strict mock).
 * - IMR1 keeps only line 6.
 */
void Ut_Exti_Deinit_SharedVectorInUse_KeepsNvicActive( void )
{
    exti_PeriphConfig_t config = Ut_Exti_Get_Config( EXTI_PIN_5, EXTI_TRIGGER_EDGE_FALLING );

    EXTI->IMR1 = UT_EXTI_LINE_MASK( EXTI_PIN_5 ) | UT_EXTI_LINE_MASK( EXTI_PIN_6 );

    Gpio_Init_ExpectAnyArgsAndReturn( GPIO_REQUEST_OK );

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Deinit( &config ) );
    TEST_ASSERT_EQUAL_HEX32( UT_EXTI_LINE_MASK( EXTI_PIN_6 ), EXTI->IMR1 );
}


/**
 * \brief   Exti_Deinit() disables the line even when NVIC fails.
 *
 * \details Presets enabled line 5, Nvic_Set_PeriphIrq_Inactive() returns error.
 *
 * \par Expected results
 * - EXTI_REQUEST_ERROR is returned.
 * - GPIO is still deinitialized, IMR1 line 5 bit is cleared.
 */
void Ut_Exti_Deinit_NvicError_ReturnsErrorButDisablesLine( void )
{
    exti_PeriphConfig_t config = Ut_Exti_Get_Config( EXTI_PIN_5, EXTI_TRIGGER_EDGE_FALLING );

    EXTI->IMR1 = UT_EXTI_LINE_MASK( EXTI_PIN_5 );

    Nvic_Set_PeriphIrq_Inactive_ExpectAndReturn( NVIC_PERIPH_IRQ_EXTI4_15, NVIC_REQUEST_ERROR );
    Gpio_Init_ExpectAnyArgsAndReturn( GPIO_REQUEST_OK );

    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Deinit( &config ) );
    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->IMR1 );
}


/**
 * \brief   Exti_Deinit() rejects invalid configuration.
 *
 * \details Calls Exti_Deinit() with EXTI_NULL_PTR, invalid pin and invalid port.
 *
 * \par Expected results
 * - EXTI_REQUEST_ERROR is returned in all cases.
 * - GPIO and NVIC are not called.
 */
void Ut_Exti_Deinit_InvalidConfig_ReturnsErrorWithoutAccess( void )
{
    exti_PeriphConfig_t config = Ut_Exti_Get_Config( EXTI_PIN_5, EXTI_TRIGGER_EDGE_FALLING );

    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Deinit( EXTI_NULL_PTR ) );

    config.ExtiPin = EXTI_PIN_CNT;
    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Deinit( &config ) );

    config = Ut_Exti_Get_Config( EXTI_PIN_5, EXTI_TRIGGER_EDGE_FALLING );
    config.ExtiPort = EXTI_PORT_CNT;
    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Deinit( &config ) );
}

/* ========================= PERIPHERAL EVENT LINES ========================== */

/**
 * \brief   Peripheral event lines of STM32C0 report their type (RM0490 Table 60).
 *
 * \par Expected results
 * - RTC (19), I2C1 (23), USART1 (25), LSE_CSS (31) and USB (36, C071) direct,
 *   VDDIO2 monitor (34, C071) configurable.
 * - Every line of \ref exti_LineId_t is reachable.
 */
void Ut_Exti_Get_LineType_AllLines_MatchRm0490( void )
{
    static const exti_LineId_t directLines[] =
    {
        EXTI_LINE_RTC,
        EXTI_LINE_I2C1_WKUP,
        EXTI_LINE_USART1_WKUP,
        EXTI_LINE_LSE_CSS,
#if defined(EXTI_IMR2_IM36)
        EXTI_LINE_USB_WKUP,
#endif /* EXTI_IMR2_IM36 */
    };
    exti_LineType_t lineType = EXTI_LINE_TYPE_CONFIGURABLE;

    for( uint32_t idx = 0u; ( sizeof( directLines ) / sizeof( directLines[ 0u ] ) ) > idx; idx++ )
    {
        TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Get_LineType( directLines[ idx ], &lineType ) );
        TEST_ASSERT_EQUAL( EXTI_LINE_TYPE_DIRECT, lineType );
    }

#if defined(EXTI_IMR2_IM34)
    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Get_LineType( UT_EXTI_CFG_LINE, &lineType ) );
    TEST_ASSERT_EQUAL( EXTI_LINE_TYPE_CONFIGURABLE, lineType );
#endif /* EXTI_IMR2_IM34 */

    for( uint32_t lineId = 0u; EXTI_LINE_CNT > lineId; lineId++ )
    {
        TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Get_LineType( (exti_LineId_t)lineId, &lineType ) );
    }

    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Get_LineType( EXTI_LINE_RTC, EXTI_NULL_PTR ) );
    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Get_LineType( EXTI_LINE_CNT, &lineType ) );
}


/**
 * \brief   Direct line (RTC, line 19) - masks only, no trigger and no pending flag.
 *
 * \par Expected results
 * - Activation with both mode: IMR1 / EMR1 line 19, RTSR1 / FTSR1 / RPR1 / FPR1 stay 0.
 * - Activation with an edge is rejected without register access.
 * - Deactivation clears the masks and keeps RPR1.
 * - Pending clear / read rejected (no pending flag in the EXTI).
 */
void Ut_Exti_DirectLine_Rtc( void )
{
    exti_LineConfig_t  lineConfig  = { .LineMode = EXTI_LINE_MODE_BOTH, .TriggerEdge = EXTI_TRIGGER_EDGE_NONE };
    exti_TriggerEdge_t pendingEdge = EXTI_TRIGGER_EDGE_NONE;

    lineConfig.TriggerEdge = EXTI_TRIGGER_EDGE_FALLING;
    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Set_LineActive( EXTI_LINE_RTC, &lineConfig ) );
    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->IMR1 );

    lineConfig.TriggerEdge = EXTI_TRIGGER_EDGE_NONE;
    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Set_LineActive( EXTI_LINE_RTC, &lineConfig ) );

    TEST_ASSERT_EQUAL_HEX32( LL_EXTI_LINE_19, EXTI->IMR1 );
    TEST_ASSERT_EQUAL_HEX32( LL_EXTI_LINE_19, EXTI->EMR1 );
    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->RTSR1 );
    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->FTSR1 );
    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->RPR1 );
    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->FPR1 );

    EXTI->RPR1 = LL_EXTI_LINE_19;

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Set_LineInactive( EXTI_LINE_RTC ) );
    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->IMR1 );
    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->EMR1 );
    TEST_ASSERT_EQUAL_HEX32( LL_EXTI_LINE_19, EXTI->RPR1 );

    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Set_LinePendingClear( EXTI_LINE_RTC ) );
    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Get_LinePending( EXTI_LINE_RTC, &pendingEdge ) );
}


/**
 * \brief   Line modes of a direct line (LSE CSS, line 31): interrupt / event only.
 */
void Ut_Exti_DirectLine_Modes( void )
{
    exti_LineConfig_t lineConfig = { .LineMode = EXTI_LINE_MODE_INTERRUPT, .TriggerEdge = EXTI_TRIGGER_EDGE_NONE };

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Set_LineActive( EXTI_LINE_LSE_CSS, &lineConfig ) );
    TEST_ASSERT_EQUAL_HEX32( LL_EXTI_LINE_31, EXTI->IMR1 );
    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->EMR1 );

    lineConfig.LineMode = EXTI_LINE_MODE_EVENT;
    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Set_LineActive( EXTI_LINE_LSE_CSS, &lineConfig ) );
    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->IMR1 );
    TEST_ASSERT_EQUAL_HEX32( LL_EXTI_LINE_31, EXTI->EMR1 );
}


/**
 * \brief   Direct line of register group 32 .. 63 (USB wake-up, line 36, STM32C071).
 */
void Ut_Exti_DirectLine_UsbRegGroup32_63( void )
{
#if defined(EXTI_IMR2_IM36)
    exti_LineConfig_t lineConfig = { .LineMode = EXTI_LINE_MODE_BOTH, .TriggerEdge = EXTI_TRIGGER_EDGE_NONE };

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Set_LineActive( EXTI_LINE_USB_WKUP, &lineConfig ) );
    TEST_ASSERT_EQUAL_HEX32( LL_EXTI_LINE_36, EXTI->IMR2 );
    TEST_ASSERT_EQUAL_HEX32( LL_EXTI_LINE_36, EXTI->EMR2 );
    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->IMR1 );

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Set_LineInactive( EXTI_LINE_USB_WKUP ) );
    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->IMR2 );
    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->EMR2 );
#else
    TEST_IGNORE_MESSAGE( "Line 36 (USB wake-up) is not present on the device" );
#endif /* EXTI_IMR2_IM36 */
}


/**
 * \brief   Configurable line (VDDIO2 monitor, line 34, STM32C071) - triggers,
 *          masks and pending flags of register group 32 .. 63.
 *
 * \par Expected results
 * - Interrupt mode, both edges: RTSR2 / FTSR2 / IMR2 line 34, EMR2 0, preset
 *   pending flags kept (activation does not clear them).
 * - No edge rejected without register access.
 * - Pending read reports rising / falling / both / none, pending clear writes
 *   RPR2 / FPR2.
 * - Deactivation clears masks and triggers, pending flags kept.
 */
void Ut_Exti_ConfigurableLine_Vddio2( void )
{
#if defined(EXTI_IMR2_IM34)
    exti_LineConfig_t  lineConfig  = { .LineMode = EXTI_LINE_MODE_INTERRUPT, .TriggerEdge = EXTI_TRIGGER_EDGE_NONE };
    exti_TriggerEdge_t pendingEdge = EXTI_TRIGGER_EDGE_NONE;

    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Set_LineActive( UT_EXTI_CFG_LINE, &lineConfig ) );
    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->IMR2 );
    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->RTSR2 );

    EXTI->RPR2 = UT_EXTI_CFG_MASK;
    EXTI->FPR2 = UT_EXTI_CFG_MASK;

    lineConfig.TriggerEdge = EXTI_TRIGGER_EDGE_BOTH;
    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Set_LineActive( UT_EXTI_CFG_LINE, &lineConfig ) );

    TEST_ASSERT_EQUAL_HEX32( UT_EXTI_CFG_MASK, EXTI->RTSR2 );
    TEST_ASSERT_EQUAL_HEX32( UT_EXTI_CFG_MASK, EXTI->FTSR2 );
    TEST_ASSERT_EQUAL_HEX32( UT_EXTI_CFG_MASK, EXTI->IMR2 );
    TEST_ASSERT_EQUAL_HEX32( 0u,               EXTI->EMR2 );
    TEST_ASSERT_EQUAL_HEX32( UT_EXTI_CFG_MASK, EXTI->RPR2 );
    TEST_ASSERT_EQUAL_HEX32( UT_EXTI_CFG_MASK, EXTI->FPR2 );
    TEST_ASSERT_EQUAL_HEX32( 0u,               EXTI->IMR1 );

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Get_LinePending( UT_EXTI_CFG_LINE, &pendingEdge ) );
    TEST_ASSERT_EQUAL( EXTI_TRIGGER_EDGE_BOTH, pendingEdge );

    EXTI->FPR2 = 0u;
    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Get_LinePending( UT_EXTI_CFG_LINE, &pendingEdge ) );
    TEST_ASSERT_EQUAL( EXTI_TRIGGER_EDGE_RAISING, pendingEdge );

    EXTI->RPR2 = 0u;
    EXTI->FPR2 = UT_EXTI_CFG_MASK;
    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Get_LinePending( UT_EXTI_CFG_LINE, &pendingEdge ) );
    TEST_ASSERT_EQUAL( EXTI_TRIGGER_EDGE_FALLING, pendingEdge );

    EXTI->FPR2 = 0u;
    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Get_LinePending( UT_EXTI_CFG_LINE, &pendingEdge ) );
    TEST_ASSERT_EQUAL( EXTI_TRIGGER_EDGE_NONE, pendingEdge );

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Set_LinePendingClear( UT_EXTI_CFG_LINE ) );
    TEST_ASSERT_EQUAL_HEX32( UT_EXTI_CFG_MASK, EXTI->RPR2 );
    TEST_ASSERT_EQUAL_HEX32( UT_EXTI_CFG_MASK, EXTI->FPR2 );

    lineConfig.LineMode    = EXTI_LINE_MODE_EVENT;
    lineConfig.TriggerEdge = EXTI_TRIGGER_EDGE_FALLING;
    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Set_LineActive( UT_EXTI_CFG_LINE, &lineConfig ) );
    TEST_ASSERT_EQUAL_HEX32( 0u,               EXTI->IMR2 );
    TEST_ASSERT_EQUAL_HEX32( UT_EXTI_CFG_MASK, EXTI->EMR2 );
    TEST_ASSERT_EQUAL_HEX32( 0u,               EXTI->RTSR2 );
    TEST_ASSERT_EQUAL_HEX32( UT_EXTI_CFG_MASK, EXTI->FTSR2 );

    TEST_ASSERT_EQUAL( EXTI_REQUEST_OK, Exti_Set_LineInactive( UT_EXTI_CFG_LINE ) );
    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->EMR2 );
    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->FTSR2 );
    TEST_ASSERT_EQUAL_HEX32( UT_EXTI_CFG_MASK, EXTI->RPR2 );
#else
    TEST_IGNORE_MESSAGE( "No configurable peripheral event line on the device" );
#endif /* EXTI_IMR2_IM34 */
}


/**
 * \brief   Peripheral line functions reject invalid parameters without register access.
 */
void Ut_Exti_PeriphLine_InvalidParams_ReturnError( void )
{
    exti_LineConfig_t  lineConfig  = { .LineMode = (exti_LineMode_t)( EXTI_LINE_MODE_BOTH + 1u ),
                                       .TriggerEdge = EXTI_TRIGGER_EDGE_NONE };
    exti_TriggerEdge_t pendingEdge = EXTI_TRIGGER_EDGE_NONE;

    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Set_LineActive( EXTI_LINE_RTC, &lineConfig ) );

    lineConfig.LineMode    = EXTI_LINE_MODE_INTERRUPT;
    lineConfig.TriggerEdge = (exti_TriggerEdge_t)( EXTI_TRIGGER_EDGE_NONE + 1u );
    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Set_LineActive( EXTI_LINE_RTC, &lineConfig ) );

    lineConfig.TriggerEdge = EXTI_TRIGGER_EDGE_NONE;
    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Set_LineActive( EXTI_LINE_CNT, &lineConfig ) );
    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Set_LineActive( EXTI_LINE_RTC, EXTI_NULL_PTR ) );
    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Set_LineInactive( EXTI_LINE_CNT ) );
    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Set_LinePendingClear( EXTI_LINE_CNT ) );
    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Get_LinePending( EXTI_LINE_CNT, &pendingEdge ) );
    TEST_ASSERT_EQUAL( EXTI_REQUEST_ERROR, Exti_Get_LinePending( EXTI_LINE_RTC, EXTI_NULL_PTR ) );

    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->IMR1 );
    TEST_ASSERT_EQUAL_HEX32( 0u, EXTI->EMR1 );
}

/* =========================== LOCAL FUNCTIONS ============================== */

/** Stub of Nvic_Set_PeriphIrq_Handler - stores registered ISR for every pin of the vector */
static nvic_RequestState_t Ut_Exti_NvicSetHandlerStub( nvic_PeriphIrqList_t     irqId,
                                                       const nvic_IsrCallback_t irqHandler,
                                                       int                      callCnt )
{
    uint32_t pinCnt = 0u;

    (void)callCnt;

    for( uint32_t pinId = 0u; EXTI_PIN_CNT > pinId; pinId++ )
    {
        const nvic_PeriphIrqList_t pinIrq = Ut_Exti_Get_PinIrq( pinId );

        if( irqId == pinIrq )
        {
            utExti_LineIsr[ pinId ] = irqHandler;
            pinCnt++;
        }
    }

    TEST_ASSERT_NOT_EQUAL_UINT32( 0u, pinCnt );

    utExti_LastHandlerIrq = irqId;

    return ( NVIC_REQUEST_OK );
}


/** Returns NVIC vector of the EXTI line of a GPIO pin (EXTI0_1, EXTI2_3, EXTI4_15) */
static nvic_PeriphIrqList_t Ut_Exti_Get_PinIrq( uint32_t pinId )
{
    nvic_PeriphIrqList_t irqId = NVIC_PERIPH_IRQ_EXTI4_15;

    if( UT_EXTI_VECTOR_0_1_LAST_PIN >= pinId )
    {
        irqId = NVIC_PERIPH_IRQ_EXTI0_1;
    }
    else if( UT_EXTI_VECTOR_2_3_LAST_PIN >= pinId )
    {
        irqId = NVIC_PERIPH_IRQ_EXTI2_3;
    }
    else
    {
        irqId = NVIC_PERIPH_IRQ_EXTI4_15;
    }

    return ( irqId );
}


/** User callback - records reported edges */
static void Ut_Exti_UserCallback( exti_TriggerEdge_t edge )
{
    if( UT_EXTI_CALLBACK_REC_CNT > utExti_CallbackCnt )
    {
        utExti_CallbackEdge[ utExti_CallbackCnt ] = edge;
    }
    else
    {
        /* Record buffer full */
    }

    utExti_CallbackCnt++;
}


/** Returns valid configuration of the line on port C */
static exti_PeriphConfig_t Ut_Exti_Get_Config( exti_PinId_t pinId, exti_TriggerEdge_t edge )
{
    exti_PeriphConfig_t config;

    config.ExtiPin         = pinId;
    config.ExtiPort        = EXTI_PORT_C;
    config.ExtiPinPull     = EXTI_PIN_PULL_UP;
    config.ExtiPinSpeed    = EXTI_PIN_SPEED_HIGH;
    config.ExtiPriority    = UT_EXTI_PRIO;
    config.ExtiTriggerEdge = edge;
    config.ExtiCallback    = Ut_Exti_UserCallback;

    return ( config );
}


/** Expects successful GPIO and NVIC configuration of the line */
static void Ut_Exti_Expect_Init( exti_PinId_t      pinId,
                                 gpio_PortId_t     gpioPort,
                                 gpio_PinPullCfg_t pull,
                                 gpio_PinSpeed_t   speed,
                                 exti_IrqPrio_t    prio )
{
    static gpio_Config_t       expectedGpio;
    const nvic_PeriphIrqList_t irqId = Ut_Exti_Get_PinIrq( (uint32_t)pinId );

    expectedGpio          = (gpio_Config_t){ 0 };
    expectedGpio.PortId   = gpioPort;
    expectedGpio.PinId    = (gpio_PinId_t)pinId;
    expectedGpio.PinMode  = GPIO_PIN_MODE_INPUT;
    expectedGpio.PinPull  = pull;
    expectedGpio.PinSpeed = speed;

    Gpio_Init_ExpectAndReturn( &expectedGpio, GPIO_REQUEST_OK );
    Nvic_Set_PeriphIrq_Prio_ExpectAndReturn( irqId, prio, NVIC_REQUEST_OK );
    Nvic_Set_PeriphIrq_Active_ExpectAndReturn( irqId, NVIC_REQUEST_OK );
}

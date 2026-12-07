
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>

/* Protocol configuration */
#define SOF                 0xAAU
#define MAX_PAYLOAD         16U
#define DEFAULT_TIMEOUT_MS  50U

/* Parser return codes */
#define FRAME_OK            1
#define FRAME_RECEIVING     0
#define CHECKSUM_ERROR     -1
#define TIMEOUT_ERROR      -2

/* Parser states */
typedef enum
{
    WAIT_SOF,
    RECEIVE_CMD,
    RECEIVE_LEN,
    RECEIVE_PAYLOAD,
    RECEIVE_CHECKSUM
} ParserState;

/* UART parser structure */
typedef struct
{
    ParserState state;

    uint8_t cmd;
    uint8_t len;
    uint8_t payload[MAX_PAYLOAD];

    uint8_t payload_index;
    uint8_t checksum;

    uint32_t last_byte_ms;
    uint32_t timeout_ms;

    uint8_t has_last_byte;

} UART_Parser;

/* Reset parser */
void UART_Reset(UART_Parser *parser)
{
    parser->state = WAIT_SOF;
    parser->cmd = 0U;
    parser->len = 0U;
    parser->payload_index = 0U;
    parser->checksum = 0U;
    parser->has_last_byte = 0U;
}

/* Initialize parser */
void UART_Init(UART_Parser *parser, uint32_t timeout_ms)
{
    UART_Reset(parser);
    parser->timeout_ms = timeout_ms;
}

/* Process one received byte */
int UART_FeedByte(UART_Parser *parser,
                  uint8_t byte,
                  uint32_t timestamp_ms)
{
    uint32_t gap_ms;

    /* Check timeout BEFORE processing current byte */
    if ((parser->state != WAIT_SOF) &&
        (parser->timeout_ms != 0U) &&
        (parser->has_last_byte != 0U))
    {
        gap_ms = timestamp_ms - parser->last_byte_ms;

        if (gap_ms > parser->timeout_ms)
        {
            UART_Reset(parser);
            return TIMEOUT_ERROR;
        }
    }

    switch (parser->state)
    {
        case WAIT_SOF:

            if (byte == SOF)
            {
                parser->state = RECEIVE_CMD;
                parser->has_last_byte = 1U;
                parser->last_byte_ms = timestamp_ms;
            }
            break;

        case RECEIVE_CMD:

            parser->cmd = byte;
            parser->checksum = byte;

            parser->state = RECEIVE_LEN;
            parser->last_byte_ms = timestamp_ms;
            break;

        case RECEIVE_LEN:

            if (byte > MAX_PAYLOAD)
            {
                UART_Reset(parser);
                return FRAME_RECEIVING;
            }

            parser->len = byte;
            parser->checksum ^= byte;

            parser->payload_index = 0U;

            parser->state = (byte == 0U) ?
                            RECEIVE_CHECKSUM :
                            RECEIVE_PAYLOAD;

            parser->last_byte_ms = timestamp_ms;
            break;

        case RECEIVE_PAYLOAD:

            parser->payload[parser->payload_index] = byte;

            parser->checksum ^= byte;
            parser->payload_index++;

            if (parser->payload_index >= parser->len)
            {
                parser->state = RECEIVE_CHECKSUM;
            }

            parser->last_byte_ms = timestamp_ms;
            break;

        case RECEIVE_CHECKSUM:

            parser->last_byte_ms = timestamp_ms;

            if (byte == parser->checksum)
            {
                parser->state = WAIT_SOF;
                parser->has_last_byte = 0U;

                return FRAME_OK;
            }
            else
            {
                UART_Reset(parser);
                return CHECKSUM_ERROR;
            }

        default:

            UART_Reset(parser);
            break;
    }

    return FRAME_RECEIVING;
}

/* Print successfully received frame */
void UART_PrintFrame(const UART_Parser *parser)
{
    uint8_t i;

    printf("FRAME OK CMD=0x%02X LEN=%u PAYLOAD=[",
           parser->cmd,
           parser->len);

    for (i = 0U; i < parser->len; i++)
    {
        printf("%02X", parser->payload[i]);

        if (i < (parser->len - 1U))
        {
            printf(" ");
        }
    }

    printf("]\n");
}

/* Feed bytes one by one with timestamps */
void UART_FeedBuffer(UART_Parser *parser,
                     const uint8_t *data,
                     const uint32_t *timestamps,
                     size_t count)
{
    size_t i;
    int result;
    uint32_t gap_ms;

    for (i = 0U; i < count; i++)
    {
        uint32_t previous_time = parser->last_byte_ms;
        uint8_t was_mid_frame = (parser->state != WAIT_SOF);

        result = UART_FeedByte(parser,
                               data[i],
                               timestamps[i]);

        printf("t=%3ums  byte=0x%02X  -> ",
               (unsigned int)timestamps[i],
               data[i]);

        if (result == FRAME_OK)
        {
            UART_PrintFrame(parser);
        }
        else if (result == CHECKSUM_ERROR)
        {
            printf("CHECKSUM ERROR -- parser reset\n");
        }
        else if (result == TIMEOUT_ERROR)
        {
            gap_ms = timestamps[i] - previous_time;

            printf("TIMEOUT (%ums gap > %ums) "
                   "-- parser reset\n",
                   (unsigned int)gap_ms,
                   (unsigned int)parser->timeout_ms);
        }
        else
        {
            if (was_mid_frame &&
                parser->state == WAIT_SOF)
            {
                printf("invalid length -- parser reset\n");
            }
            else
            {
                printf("receiving...\n");
            }
        }
    }
}

/* Test 1: Clean valid frame */
void Test1(void)
{
    UART_Parser parser;

    const uint8_t data[] =
    {
        0xAA, 0x01, 0x03, 0x10, 0x20, 0x30, 0x22
    };

    const uint32_t time[] =
    {
        0, 5, 10, 15, 20, 25, 30
    };

    printf("\n========== TEST 1: VALID FRAME ==========\n");

    UART_Init(&parser, DEFAULT_TIMEOUT_MS);

    UART_FeedBuffer(&parser, data, time,
                    sizeof(data) / sizeof(data[0]));
}

/* Test 2: Timeout and recovery */
void Test2(void)
{
    UART_Parser parser;

    /*
       First AA at 200ms triggers timeout.
       Second AA at 200ms starts the recovery frame.
    */

    const uint8_t data[] =
    {
        0xAA, 0x01, 0x03, 0x10,
        0xAA, 0xAA, 0x05, 0x01, 0x7F, 0x7B
    };

    const uint32_t time[] =
    {
        0, 5, 10, 15,
        200, 200, 205, 210, 215, 220
    };

    printf("\n========== TEST 2: TIMEOUT RECOVERY ==========\n");

    UART_Init(&parser, DEFAULT_TIMEOUT_MS);

    UART_FeedBuffer(&parser, data, time,
                    sizeof(data) / sizeof(data[0]));
}

/* Test 3: Two valid frames back-to-back */
void Test3(void)
{
    UART_Parser parser;

    const uint8_t data[] =
    {
        0xAA, 0x03, 0x01, 0x55, 0x57,
        0xAA, 0x04, 0x02, 0xAA, 0xBB, 0x17
    };

    const uint32_t time[] =
    {
        0, 5, 10, 15, 20,
        25, 30, 35, 40, 45, 50
    };

    printf("\n========== TEST 3: BACK-TO-BACK FRAMES ==========\n");

    UART_Init(&parser, DEFAULT_TIMEOUT_MS);

    UART_FeedBuffer(&parser, data, time,
                    sizeof(data) / sizeof(data[0]));
}

/* Test 4: Timeout disabled */
void Test4(void)
{
    UART_Parser parser;

    const uint8_t data[] =
    {
        0xAA, 0x01, 0x03, 0x10,
        0xAA, 0xAA, 0x05, 0x01, 0x7F, 0x7B
    };

    const uint32_t time[] =
    {
        0, 5, 10, 15,
        200, 200, 205, 210, 215, 220
    };

    printf("\n========== TEST 4: TIMEOUT DISABLED ==========\n");

    UART_Init(&parser, 0U);

    UART_FeedBuffer(&parser, data, time,
                    sizeof(data) / sizeof(data[0]));

    printf("Timeout checking is disabled. "
           "The partial frame reaches checksum verification "
           "and produces a checksum error.\n");
}

/* Main function */
int main(void)
{
    Test1();
    Test2();
    Test3();
    Test4();

    return EXIT_SUCCESS;
}

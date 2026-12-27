/*
 * cli_core.h - what the command lines of both boards share: putting received bytes together
 * to lines, the queue of bytes to send, splitting a line into words, finding the command and
 * checking numbers. No ST or FreeRTOS here: the board has the UART, the task and the locks.
 *
 * First version by Cole Bardin (cab572@drexel.edu). Author: Mahad Faisal* (2026)
 */
#ifndef CLI_CORE_H
#define CLI_CORE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* ---------------------------------------------- lines in
 * The UART interrupt calls cli_lines_byte(), the task cli_lines_take() with that interrupt
 * masked. \r or \n ends a line, empty ones don't count. A line that is too long or has a
 * control character in it (noise) is dropped as a whole, so no half command ever runs. */
typedef struct cli_lines
{
    /* set by the board, cli_lines_init() */
    char *line;                 /* size bytes: the line that comes in now */
    char *queue;                /* depth * size bytes: whole lines that wait for the task */
    uint16_t size;
    uint8_t depth;
    /* Sees every whole line first, in the interrupt. True: done with it, not queued. NULL: none. */
    bool (*urgent)(struct cli_lines *in, const char *line);

    volatile uint16_t index;    /* bytes of the line that comes in now */
    volatile uint8_t head, tail, count, most;
    volatile bool discard;      /* the rest of this line is thrown away */
    volatile uint32_t lines, too_long, queue_full, dropped;
} cli_lines_t;

void cli_lines_init(cli_lines_t *in, char *line, char *queue, uint16_t size, uint8_t depth);
void cli_lines_byte(cli_lines_t *in, uint8_t c);
/* The oldest waiting line, size bytes at `out`. False: none. */
bool cli_lines_take(cli_lines_t *in, char *out);
/* After a UART error: a byte is lost, so the line that comes in now is thrown away. */
void cli_lines_damaged(cli_lines_t *in);
/* Also throws away the lines that wait. */
void cli_lines_clear(cli_lines_t *in);

/* ---------------------------------------------- bytes out
 * A ring that the task fills and the UART empties in pieces. All calls with the UART's
 * interrupt masked, or in it. `size` has to be a power of two. */
typedef struct
{
    uint8_t *bytes;
    uint32_t size, piece;       /* piece: most bytes for one send */
    volatile uint32_t in, out;  /* bytes so far, they wrap */
    volatile uint32_t sending;  /* of the piece that the UART has now, 0: idle */
} cli_ring_t;

void cli_ring_init(cli_ring_t *ring, uint8_t *bytes, uint32_t size, uint32_t piece);
static inline uint32_t cli_ring_used(const cli_ring_t *ring) { return ring->in - ring->out; }
static inline uint32_t cli_ring_free(const cli_ring_t *ring) { return ring->size - (ring->in - ring->out); }
/* The caller makes sure that there is room. */
static inline void cli_ring_put(cli_ring_t *ring, uint8_t byte) { ring->bytes[ring->in % ring->size] = byte; ring->in++; }
/* The next piece for the UART, or 0 bytes: nothing waits or the last piece is not out yet.
 * If the UART refuses it, call cli_ring_refused() and try again later. */
uint32_t cli_ring_next(cli_ring_t *ring, const uint8_t **piece);
static inline void cli_ring_refused(cli_ring_t *ring) { ring->sending = 0u; }
/* The piece is out. Returns its bytes. */
uint32_t cli_ring_sent(cli_ring_t *ring);
void cli_ring_clear(cli_ring_t *ring);

/* ---------------------------------------------- words, commands and numbers */
typedef struct
{
    char *name;
    int (*func)(int argc, char *argv[]);
    char *desc;
} command_t;

/* NULL: no such command. */
const command_t *cli_find(const command_t *commands, size_t count, const char *name);
/* Splits s in place at any character of delim. At most maxtoks - 1 words, then NULL. */
int tokenize(char *s, char *toks[], int maxtoks, char *delim);
/* The whole text has to be a number in the range, otherwise false and *value_out stays. */
bool cli_parse_int_range(const char *arg, int min_value, int max_value, int *value_out);
bool cli_parse_u32(const char *arg, int base, uint32_t *value_out);
#endif

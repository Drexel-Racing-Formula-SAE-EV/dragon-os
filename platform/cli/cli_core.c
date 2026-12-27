/* cli_core.c - see cli_core.h. Author: Mahad Faisal* (2026) */
#include "platform/cli/cli_core.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

void cli_lines_init(cli_lines_t *in, char *line, char *queue, uint16_t size, uint8_t depth)
{
    memset(in, 0, sizeof(*in));
    in->line = line;
    in->queue = queue;
    in->size = size;
    in->depth = depth;
}

static void line_end(cli_lines_t *in)
{
    if(in->discard || (in->index == 0u))
    {
        in->discard = false;
        in->index = 0u;
        return;
    }
    in->line[in->index] = '\0';
    in->index = 0u;
    in->lines++;
    if((in->urgent != NULL) && in->urgent(in, in->line)) return;
    if(in->count == in->depth)
    {
        in->queue_full++;
        in->dropped++;
        return;
    }
    memcpy(&in->queue[(size_t)in->head * in->size], in->line, in->size);
    in->head = (uint8_t)((in->head + 1u) % in->depth);
    in->count++;
    if(in->count > in->most) in->most = in->count;
}

void cli_lines_byte(cli_lines_t *in, uint8_t c)
{
    if((c == '\r') || (c == '\n'))
    {
        line_end(in);
    }
    else if(in->discard)
    {
        return;
    }
    else if((c == '\b') || (c == 127u))
    {
        if(in->index != 0u) in->index--;
    }
    else if((c < 32u) && (c != '\t'))
    {
        in->discard = true;
        in->dropped++;
    }
    else if(in->index < (in->size - 1u))
    {
        in->line[in->index++] = (char)c;
    }
    else
    {
        in->discard = true;
        in->too_long++;
        in->dropped++;
    }
}

bool cli_lines_take(cli_lines_t *in, char *out)
{
    if(in->count == 0u) return false;
    memcpy(out, &in->queue[(size_t)in->tail * in->size], in->size);
    in->tail = (uint8_t)((in->tail + 1u) % in->depth);
    in->count--;
    return true;
}

void cli_lines_damaged(cli_lines_t *in)
{
    in->index = 0u;
    in->discard = true;
}

void cli_lines_clear(cli_lines_t *in)
{
    in->head = in->tail = in->count = 0u;
}

void cli_ring_init(cli_ring_t *ring, uint8_t *bytes, uint32_t size, uint32_t piece)
{
    memset(ring, 0, sizeof(*ring));
    ring->bytes = bytes;
    ring->size = size;
    ring->piece = piece;
}

uint32_t cli_ring_next(cli_ring_t *ring, const uint8_t **piece)
{
    if(ring->sending != 0u) return 0u;
    const uint32_t at = ring->out % ring->size;
    uint32_t n = cli_ring_used(ring);
    if(n > (ring->size - at)) n = ring->size - at;
    if(n > ring->piece) n = ring->piece;
    *piece = &ring->bytes[at];
    ring->sending = n;
    return n;
}

uint32_t cli_ring_sent(cli_ring_t *ring)
{
    const uint32_t n = ring->sending;
    ring->out += n;
    ring->sending = 0u;
    return n;
}

void cli_ring_clear(cli_ring_t *ring)
{
    ring->sending = 0u;
    ring->out = ring->in;
}

const command_t *cli_find(const command_t *commands, size_t count, const char *name)
{
    for(size_t i = 0u; i < count; i++)
    {
        if(strcmp(commands[i].name, name) == 0) return &commands[i];
    }
    return NULL;
}

int tokenize(char *s, char *toks[], int maxtoks, char *delim)
{
    int count = 0;
    if((s == NULL) || (toks == NULL) || (delim == NULL) || (maxtoks <= 0)) return 0;
    if(maxtoks > 1)
    {
        for(char *tok = strtok(s, delim); (tok != NULL) && (count < (maxtoks - 1)); tok = strtok(NULL, delim))
        {
            toks[count++] = tok;
        }
    }
    toks[count] = NULL;
    return count;
}

bool cli_parse_int_range(const char *arg, int min_value, int max_value, int *value_out)
{
    if((arg == NULL) || (value_out == NULL) || (min_value > max_value)) return false;
    char *end = NULL;
    errno = 0;
    const long parsed = strtol(arg, &end, 10);
    if((errno == ERANGE) || (end == arg) || (*end != '\0') ||
       (parsed < (long)min_value) || (parsed > (long)max_value)) return false;
    *value_out = (int)parsed;
    return true;
}

bool cli_parse_u32(const char *arg, int base, uint32_t *value_out)
{
    if((arg == NULL) || (value_out == NULL) || (*arg == '\0') || (*arg == '-')) return false;
    char *end = NULL;
    errno = 0;
    const unsigned long parsed = strtoul(arg, &end, base);
    if((errno == ERANGE) || (end == arg) || (*end != '\0') || (parsed > (unsigned long)UINT32_MAX)) return false;
    *value_out = (uint32_t)parsed;
    return true;
}

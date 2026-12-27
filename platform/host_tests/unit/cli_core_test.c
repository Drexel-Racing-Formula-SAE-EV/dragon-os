/* cli_core_test.c - lines in, bytes out, words, commands and numbers.
 * Author: Mahad Faisal* (2026) */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform/cli/cli_core.h"

#define SIZE 8u
static char line[SIZE], queue[2][SIZE], got[SIZE];
static cli_lines_t in;

static void feed(const char *s) { while(*s != '\0') cli_lines_byte(&in, (uint8_t)*s++); }
static bool next_is(const char *want) { return cli_lines_take(&in, got) && (strcmp(got, want) == 0); }
static bool stop(cli_lines_t *lines, const char *s)
{
    if(strcmp(s, "stop") != 0) return false;
    cli_lines_clear(lines);
    return true;
}

static void lines(void)
{
    cli_lines_init(&in, line, &queue[0][0], SIZE, 2u);
    feed("\r\n\nab\r\ncd\n");
    assert(in.count == 2u && in.lines == 2u && next_is("ab") && next_is("cd") && !cli_lines_take(&in, got));
    feed("1\r2\r3\r");                              /* the third finds no place */
    assert(in.queue_full == 1u && in.most == 2u && next_is("1") && next_is("2"));
    feed("\bxy\b\177z\t\r"); assert(next_is("z\t"));
    feed("1234567\r12345678\r9\r");                 /* 7 fit, 8 don't, the next line is whole again */
    assert(in.too_long == 1u && next_is("1234567") && next_is("9"));
    feed("a\001bc\rd\r"); assert(next_is("d") && in.count == 0u);
    feed("ab"); cli_lines_damaged(&in); feed("cd\re\r"); assert(next_is("e") && in.count == 0u);
    in.urgent = stop;
    feed("a\rstop\r"); assert(in.count == 0u);
    feed("b\r"); assert(next_is("b"));
}

static void ring(void)
{
    static uint8_t bytes[16], sent[100000];
    cli_ring_t r;
    const uint8_t *piece = NULL;
    uint32_t put = 0u, out = 0u;
    cli_ring_init(&r, bytes, sizeof(bytes), 5u);
    r.in = r.out = UINT32_MAX - 40u;                /* the counters wrap on the way */
    assert(cli_ring_next(&r, &piece) == 0u);
    while(out < sizeof(sent))
    {
        for(uint32_t n = (uint32_t)rand() % 9u; (n != 0u) && (cli_ring_free(&r) != 0u); n--) cli_ring_put(&r, (uint8_t)(put++ * 7u));
        const uint32_t n = cli_ring_next(&r, &piece);
        if(n == 0u) continue;
        assert((n <= 5u) && (piece + n <= bytes + sizeof(bytes)) && cli_ring_next(&r, &piece) == 0u);
        if((rand() % 4) == 0) { cli_ring_refused(&r); continue; }   /* later, the same bytes */
        for(uint32_t i = 0u; (i < n) && (out < sizeof(sent)); i++) sent[out++] = piece[i];
        assert(cli_ring_sent(&r) == n && cli_ring_used(&r) + cli_ring_free(&r) == sizeof(bytes));
    }
    for(uint32_t i = 0u; i < sizeof(sent); i++) assert(sent[i] == (uint8_t)(i * 7u));
    cli_ring_clear(&r);
    assert(cli_ring_used(&r) == 0u && cli_ring_next(&r, &piece) == 0u);
}

static void words(void)
{
    char text[] = "sd   soak\t100", one[] = "a b";
    char *w[4];
    assert(tokenize(text, w, 4, " \t") == 3 && strcmp(w[1], "soak") == 0 && strcmp(w[2], "100") == 0 && w[3] == NULL);
    assert(tokenize(one, w, 2, " ") == 1 && strcmp(w[0], "a") == 0 && w[1] == NULL);
    assert(tokenize(one, w, 1, " ") == 0 && w[0] == NULL && tokenize(NULL, w, 4, " ") == 0);
    const command_t commands[] = {{"help", NULL, ""}, {"status", NULL, ""}};
    assert(cli_find(commands, 2u, "status") == &commands[1] && cli_find(commands, 2u, "stat") == NULL);

    int n = 5; uint32_t u = 5u;
    assert(cli_parse_int_range("-3", -3, 9, &n) && n == -3);
    assert(!cli_parse_int_range("10", -3, 9, &n) && !cli_parse_int_range("4x", -3, 9, &n) && n == -3);
    assert(!cli_parse_int_range("", 0, 9, &n) && !cli_parse_int_range("99999999999999999999", 0, 9, &n));
    assert(cli_parse_u32("0x10", 0, &u) && u == 16u && cli_parse_u32("4294967295", 10, &u) && u == UINT32_MAX);
    assert(!cli_parse_u32("-1", 10, &u) && !cli_parse_u32("4294967296", 10, &u) && !cli_parse_u32("", 10, &u));
}

int main(void)
{
    lines();
    ring();
    words();
    puts("PASS command line: lines, output ring, words, commands and numbers");
    return 0;
}

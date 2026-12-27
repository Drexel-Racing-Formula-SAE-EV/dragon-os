/* platform/sensor/sensor.c: for every count the same value and state as the ECU code before it.
 * Author: Mahad Faisal* (2026) */
#include <math.h>

#include "adc_fake.h"
#include "check.h"
#include "platform/sensor/sensor.h"

static ADC_HandleTypeDef converter;
#define INPUT(channel) { &converter, (channel), ADC_SAMPLETIME_56CYCLES, 10u, false }

/* The rows of ECU/board/sensors.c. */
static const sensor_t pressure = { "coolant pressure", "psi", true, INPUT(7u), 290u, 3846u,
    SENSOR_VOLTS(1.5f, 0.5f, 25.0f, 100.0f), 1u };
static const sensor_t coolant = { "coolant in", "C", true, INPUT(15u), 68u, 3815u,
    SENSOR_THERMISTOR(1000.0f, 1.58954030e-3f, 2.65781670e-4f, -1.04527165e-7f), 1u };
/* Pedals and brakes with the numbers in the settings file today. The pedals count down. */
static const sensor_t pedal_1 = { "pedal 1", "%", true, INPUT(1u), 3033u, 4040u,
    SENSOR_LINE(3183, 3883, 0, 100), 10u };
static const sensor_t pedal_2 = { "pedal 2", "%", true, INPUT(2u), 1998u, 3453u,
    SENSOR_LINE(2148, 3248, 0, 100), 10u };
static const sensor_t brake_1 = { "brake 1", "%", true, INPUT(3u), 100u, 3000u,
    SENSOR_LINE(421, 1566, 0, 100), 1u };
static const sensor_t brake_2 = { "brake 2", "%", true, INPUT(4u), 100u, 3000u,
    SENSOR_LINE(420, 1274, 0, 100), 1u };

/* What the ECU did: drivers/sensors/sensor.c, poten.c, pressure_sensor.c and map.c. On the
 * chip long double is a double. */
static float volts_before(float count)
{
    const float value = 25.0f * ((((count * 3.3f) / 4095.0f) * 1.5f) - 0.5f);
    return (value < 0.0f) ? 0.0f : ((value > 100.0f) ? 100.0f : value);
}
static float thermistor_before(float count)
{
    const float log_r = logf(1000.0f * count / (4095.0f - count));
    return (1.0f / (1.58954030e-3f + (2.65781670e-4f * log_r) + (-1.04527165e-7f * log_r * log_r * log_r))) - 273.15f;
}
static float line_before(long count, long in_min, long in_max)
{
    float raw = (float)(0.0 + (((double)(count - in_min) * 100.0) / (double)(in_max - in_min)));
    if(raw > 100.0f) raw = 100.0f;
    else if(raw < 0.0f) raw = 0.0f;
    return raw;
}
typedef struct { float hist[10]; uint8_t hist_count; } poten_before_t;
static float average_before(poten_before_t *root, float raw)
{
    float percent = 0;
    for(int i = 0; i < 9; i++)
    {
        root->hist[9 - i] = root->hist[8 - i];
        percent += root->hist[9 - i];
    }
    root->hist[0] = raw;
    percent += raw;
    if(root->hist_count < 10) root->hist_count++;
    return percent / (float)root->hist_count;
}

static bool same(float a, float b) { return memcmp(&a, &b, sizeof(a)) == 0; }

static void every_count(void)
{
    static const struct { const sensor_t *s; long from, to; } line[] = {
        { &pedal_1, 3183, 3883 }, { &pedal_2, 2148, 3248 }, { &brake_1, 421, 1566 }, { &brake_2, 420, 1274 } };
    for(uint32_t count = 0u; count <= 4095u; count++)
    {
        const uint16_t c = (uint16_t)count;
        sensor_value_t v = sensor_convert(&pressure, c);
        const sensor_state_t p = (c < 290u) ? SENSOR_TOO_LOW : ((c > 3846u) ? SENSOR_TOO_HIGH : SENSOR_OK);
        CHECK(v.state == p && v.count == c);
        CHECK((p == SENSOR_OK) ? same(v.now, volts_before((float)c)) : isnan(v.now));
        v = sensor_convert(&coolant, c);
        const sensor_state_t t = (c < 68u) ? SENSOR_TOO_LOW : ((c > 3815u) ? SENSOR_TOO_HIGH : SENSOR_OK);
        CHECK(v.state == t && ((t == SENSOR_OK) ? same(v.now, thermistor_before((float)c)) : isnan(v.now)));
        for(unsigned i = 0u; i < 4u; i++)
        {
            v = sensor_convert(line[i].s, c);
            const bool ok = (c >= line[i].s->low) && (c <= line[i].s->high);
            CHECK((v.state == SENSOR_OK) == ok);
            CHECK(ok ? (v.now == line_before(c, line[i].from, line[i].to)) : (isnan(v.now) && isnan(v.smooth)));
            if(ok) CHECK(same(v.now, v.smooth));
        }
    }
    /* A line that ends somewhere else than 0 and 100, either way round. */
    static const sensor_t other = { "x", "V", true, INPUT(1u), 0u, 4095u, SENSOR_LINE(1000, 2000, 5, -5), 1u };
    CHECK(sensor_convert(&other, 1500u).now == 0.0f && sensor_convert(&other, 1000u).now == 5.0f);
    CHECK(sensor_convert(&other, 0u).now == 5.0f && sensor_convert(&other, 4000u).now == -5.0f);
    /* Both points the same: a number, not a division by zero. */
    static const sensor_t flat = { "x", "V", true, INPUT(1u), 0u, 4095u, SENSOR_LINE(1000, 1000, 0, 100), 1u };
    CHECK(sensor_convert(&flat, 1000u).now == 0.0f && sensor_convert(&flat, 9u).now == 0.0f);
}

static void single_reads(void)
{
    memset(&adc_fake, 0, sizeof(adc_fake));
    adc_fake.count[15] = 2000u;
    sensor_value_t v = sensor_read(&coolant, NULL);
    CHECK(v.state == SENSOR_OK && v.count == 2000u && same(v.now, thermistor_before(2000.0f)) && same(v.now, v.smooth));

    /* A failed reading is never the one before it. */
    HAL_StatusTypeDef *const step[] = { &adc_fake.config, &adc_fake.start, &adc_fake.poll, &adc_fake.stop };
    for(unsigned i = 0u; i < 4u; i++)
    {
        *step[i] = HAL_ERROR;
        v = sensor_read(&coolant, NULL);
        CHECK(v.state == SENSOR_NO_READING && isnan(v.now) && isnan(v.smooth) && v.count == 0u);
        *step[i] = HAL_OK;
    }

    /* Not fitted: the converter is left alone. */
    sensor_t missing = coolant;
    missing.fitted = false;
    adc_fake.configs = adc_fake.starts = 0;
    v = sensor_read(&missing, NULL);
    CHECK(v.state == SENSOR_NOT_FITTED && isnan(v.now) && v.count == 0u);
    CHECK(adc_fake.configs == 0 && adc_fake.starts == 0);
}

/* The pedals: random counts, a tenth of them out of range or not read at all. */
static void averages(void)
{
    sensor_mem_t mem[2] = { 0 };
    poten_before_t before[2] = { 0 };
    int bad = 0, good = 0;
    srand(1);
    memset(&adc_fake, 0, sizeof(adc_fake));
    for(int i = 0; i < 20000; i++)
    {
        adc_fake.count[1] = (uint16_t)(3033 + rand() % 1008);
        adc_fake.count[2] = (uint16_t)(1998 + rand() % 1456);
        if(rand() % 20 == 0) adc_fake.count[1 + rand() % 2] = (rand() % 2) ? 4095u : 3u;
        adc_fake.poll = (rand() % 20 == 0) ? HAL_TIMEOUT : HAL_OK;
        const bool range_ok = adc_fake.poll == HAL_OK && adc_fake.count[1] >= 3033u && adc_fake.count[1] <= 4040u &&
                              adc_fake.count[2] >= 1998u && adc_fake.count[2] <= 3453u;
        const sensor_pair_t p = sensor_read_pair(&pedal_1, &pedal_2, mem);
        CHECK(p.both_ok == range_ok && p.both_read == (adc_fake.poll == HAL_OK));
        if(!range_ok) { CHECK(isnan(p.gap)); bad++; continue; }
        good++;
        const float raw_1 = line_before(adc_fake.count[1], 3183, 3883), raw_2 = line_before(adc_fake.count[2], 2148, 3248);
        CHECK(p.a.now == raw_1 && p.b.now == raw_2 && same(p.gap, fabsf(raw_1 - raw_2)));
        CHECK(same(p.a.smooth, average_before(&before[0], raw_1)) && same(p.b.smooth, average_before(&before[1], raw_2)));
    }
    CHECK(bad > 1000 && good > 10000);

    /* One sensor on its own: a bad reading stays out too. */
    sensor_mem_t one = { 0 };
    adc_fake.poll = HAL_OK;
    adc_fake.count[1] = 3183u;
    CHECK(sensor_read(&pedal_1, &one).smooth == 0.0f);
    adc_fake.count[1] = 4095u;
    CHECK(isnan(sensor_read(&pedal_1, &one).smooth));
    adc_fake.count[1] = 3883u;
    CHECK(sensor_read(&pedal_1, &one).smooth == 50.0f);
    /* No memory, no average. More than there is room for: the most there is. */
    CHECK(sensor_read(&pedal_1, NULL).smooth == 100.0f);
    sensor_t greedy = pedal_1;
    greedy.average = 200u;
    for(int i = 0; i < 30; i++) CHECK(sensor_read(&greedy, &one).state == SENSOR_OK);
    CHECK(sensor_read(&greedy, &one).smooth == 100.0f);
}

static void pairs(void)
{
    memset(&adc_fake, 0, sizeof(adc_fake));
    adc_fake.count[3] = 421u;
    adc_fake.count[4] = 1274u;
    sensor_pair_t p = sensor_read_pair(&brake_1, &brake_2, NULL);
    CHECK(p.both_ok && p.both_read && p.gap == 100.0f && p.a.now == 0.0f && p.b.now == 100.0f);
    /* One brake sensor out of range: the other one keeps its value, for a build that goes on with it. */
    adc_fake.count[3] = 4u;
    p = sensor_read_pair(&brake_1, &brake_2, NULL);
    CHECK(!p.both_ok && p.both_read && p.a.state == SENSOR_TOO_LOW && p.b.state == SENSOR_OK && p.b.now == 100.0f);
    /* The converter is dead: it is asked once, not twice. */
    adc_fake.poll = HAL_TIMEOUT;
    adc_fake.starts = 0;
    p = sensor_read_pair(&brake_1, &brake_2, NULL);
    CHECK(!p.both_read && adc_fake.starts == 1 && p.a.state == SENSOR_NO_READING && p.b.state == SENSOR_NO_READING);
}

static void the_rest(void)
{
    sensor_sweep_t sweep = { 0 };
    sensor_sweep_add(&sweep, 500u);
    CHECK(sweep.any && sweep.lowest == 500u && sweep.highest == 500u);
    sensor_sweep_add(&sweep, 700u);
    sensor_sweep_add(&sweep, 300u);
    sensor_sweep_add(&sweep, 400u);
    CHECK(sweep.lowest == 300u && sweep.highest == 700u);

    char line[80];
    sensor_value_t v = { SENSOR_OK, -0.26f, -0.26f, 3120u };
    sensor_print(line, sizeof(line), &pedal_1, &v);
    CHECK(strcmp(line, "pedal 1           3120     -0.3 %    ok") == 0);
    v = (sensor_value_t){ SENSOR_OK, 99.96f, 99.96f, 12u };
    sensor_print(line, sizeof(line), &pressure, &v);
    CHECK(strcmp(line, "coolant pressure    12    100.0 psi  ok") == 0);
    v = sensor_convert(&brake_1, 4u);
    sensor_print(line, sizeof(line), &brake_1, &v);
    CHECK(strcmp(line, "brake 1              4       -- %    too low") == 0);
    v = (sensor_value_t){ SENSOR_NOT_FITTED, NAN, NAN, 0u };
    sensor_print(line, sizeof(line), &coolant, &v);
    CHECK(strcmp(line, "coolant in          --       -- C    not fitted") == 0);
    CHECK(sensor_print(line, 8u, &coolant, &v) > 8 && strlen(line) == 7u);
    CHECK(strcmp(sensor_state_name(SENSOR_NO_READING), "no reading") == 0);
    CHECK(strcmp(sensor_state_name(SENSOR_TOO_HIGH), "too high") == 0);
    CHECK(strcmp(sensor_state_name((sensor_state_t)99), "?") == 0);
}

int main(void)
{
    every_count();
    single_reads();
    averages();
    pairs();
    the_rest();
    puts("sensor ok");
    return 0;
}

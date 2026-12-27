/* platform/hw/adc.c: the reads of both boards, with every step failing in turn.
 * Author: Mahad Faisal* (2026) */
#include "adc_fake.h"
#include "check.h"
#include "platform/hw/adc.h"

static ADC_HandleTypeDef converter;
static const adc_t ecu = { &converter, 7u, ADC_SAMPLETIME_56CYCLES, 10u, false };
static const adc_t ams = { &converter, 3u, ADC_SAMPLETIME_480CYCLES, 5u, true };
static const adc_t fixed = { &converter, ADC_FIXED_CHANNEL, 0u, 10u, false };

static void fresh(void)
{
    memset(&adc_fake, 0, sizeof(adc_fake));
    adc_fake.count[3] = 333u;
    adc_fake.count[7] = 777u;
}

int main(void)
{
    uint16_t count = 1u;

    fresh();
    CHECK(adc_read(&ecu, &count) == HAL_OK && count == 777u);
    CHECK(adc_fake.selected.Channel == 7u && adc_fake.selected.Rank == 1u);
    CHECK(adc_fake.selected.SamplingTime == ADC_SAMPLETIME_56CYCLES && adc_fake.selected.Offset == 0u);
    CHECK(adc_fake.timeout == 10u && adc_fake.stops == 1);
    CHECK(adc_read(&ams, &count) == HAL_OK && count == 333u);
    CHECK(adc_fake.selected.SamplingTime == ADC_SAMPLETIME_480CYCLES && adc_fake.timeout == 5u);

    /* A fixed channel is never set up again. */
    fresh();
    adc_fake.selected.Channel = 3u;
    CHECK(adc_read(&fixed, &count) == HAL_OK && count == 333u && adc_fake.configs == 0);

    /* A channel that cannot be selected: no conversion of whatever was selected before. */
    fresh();
    count = 1u;
    adc_fake.config = HAL_BUSY;
    CHECK(adc_read(&ecu, &count) == HAL_BUSY && count == 1u && adc_fake.starts == 0);

    fresh();
    adc_fake.start = HAL_BUSY;
    CHECK(adc_read(&ecu, &count) == HAL_BUSY && count == 1u);

    /* After a time-out the converter is stopped all the same. */
    fresh();
    adc_fake.poll = HAL_TIMEOUT;
    CHECK(adc_read(&ecu, &count) == HAL_TIMEOUT && count == 1u && adc_fake.stops == 1);
    adc_fake.stop = HAL_ERROR;
    CHECK(adc_read(&ecu, &count) == HAL_TIMEOUT && count == 1u);
    CHECK(adc_read(&ams, &count) == HAL_TIMEOUT && count == 1u);

    /* The one difference between the boards. */
    fresh();
    adc_fake.stop = HAL_ERROR;
    CHECK(adc_read(&ecu, &count) == HAL_ERROR);
    CHECK(adc_read(&ams, &count) == HAL_OK && count == 333u);

    fresh();
    const adc_t none = { NULL, 3u, 0u, 5u, false };
    CHECK(adc_read(NULL, &count) == HAL_ERROR && adc_read(&ecu, NULL) == HAL_ERROR);
    CHECK(adc_read(&none, &count) == HAL_ERROR && adc_sample(&none, &count) == HAL_ERROR);
    puts("adc ok");
    return 0;
}

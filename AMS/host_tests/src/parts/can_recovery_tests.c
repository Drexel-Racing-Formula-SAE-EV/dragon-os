/*
 * Author: Mahad Faisal* (2026)
 * AMS host tests: CAN bus-off recovery and safety policy by state.
 * Included by ams_host_test_runner.c, not compiled on its own.
 */

static void test_can_busoff_sets_fault_and_recovers(void)
{
    /* The IRQ records bus-off. ABOM can rejoin before the CAN task
     * resumes application TX. No ISR performs re-init. */
    init_fake_app();
    app.board.canbus.initialized = true;
    app.board.canbus.started = true;
    app.board.canbus.notification_active = true;
    charger_init(&app.board.charger, &app.board.canbus);
    app.state = STATE_CHARGE;
    app.bms_state = true;
    bms_pin_state = GPIO_PIN_SET;
    fake_tick = 100u;
    fake_can_error = HAL_CAN_ERROR_BOF;

    uint32_t epoch_before = app.board.canbus.tx_scheduler.controller_epoch;
    canbus_irq_handler();
    CHECK(app.can_authority_ready == false);
    CHECK(app.can_busoff_recovery_active == true);
    CHECK(app.can_busoff_recovery_start_tick == 100u);
    CHECK(app.can_busoff_recovery_state == (uint8_t)STATE_CHARGE);
    CHECK(app.can_busoff_hard_fault_latched == true);
    CHECK(app.can_busoff_policy_latch_reason ==
          AMS_CAN_POLICY_LATCH_CHARGE_BUSOFF);
    CHECK(app.bms_state == false);
    CHECK(bms_pin_state == GPIO_PIN_RESET);

    /* Task observation may be nearly one CAN period later, but the safety
     * epoch and state classification remain those of the physical BOFF ISR. */
    fake_tick = 190u;
    app.state = STATE_DISCARGE;
    canbus_poll_errors(&app.board.canbus, &app);
    CHECK(app.can_busoff_recovery_start_tick == 100u);
    CHECK(app.can_busoff_recovery_state == (uint8_t)STATE_CHARGE);
    CHECK(app.canbus_fault == true);
    CHECK(app.can_busoff_fault == true);
    CHECK(app.can_recover_pending == true);
    CHECK(app.can_busoff_count == 1u);
    CHECK(app.board.canbus.tx_phase != CANBUS_TX_RUNNING);
    /* Bus-off first suspends/aborts owned mailboxes. The scheduler epoch is
     * reset only after ABOM recovery and mailbox settlement completes. */
    CHECK(app.board.canbus.tx_scheduler.controller_epoch == epoch_before);
    CHECK(app.charger_fault == true);
    CHECK(app.board.charger.communication_fail == true);
    CHECK(app.can_busoff_recovery_active == true);
    CHECK(app.can_authority_ready == false);
    CHECK(app.can_busoff_hard_fault_latched == true);
    CHECK(app.can_busoff_policy_latch_reason ==
          AMS_CAN_POLICY_LATCH_CHARGE_BUSOFF);
    CHECK(app.bms_state == false);
    CHECK(bms_pin_state == GPIO_PIN_RESET);

    /* Host controller reports CAN_ON_BUS, modeling ABOM having electrically
     * rejoined. Firmware then owns the supervised resume decision. */
    fake_tick += 5u;
    canbus_poll_errors(&app.board.canbus, &app);
    CHECK(app.can_busoff_fault == false);
    CHECK(app.can_recover_pending == false);
    CHECK(app.can_recover_count == 1u);
    CHECK(app.board.canbus.tx_scheduler.controller_epoch != epoch_before);
    CHECK(app.can_error_code == HAL_CAN_ERROR_NONE);
    CHECK(app.canbus_fault == false);
    CHECK(fake_can_error == HAL_CAN_ERROR_NONE);
    CHECK(app.board.canbus.tx_phase != CANBUS_TX_RUNNING);
    CHECK(app.board.canbus.tx_phase == CANBUS_TX_REFRESH);
    CHECK(app.can_busoff_recovery_active == true);
    CHECK(app.can_authority_ready == false);
    CHECK(app.can_busoff_hard_fault_latched == true);

    /* If the controller has not rejoined, transport stays faulted but
     * the IRQ does not restart the controller. */
    init_fake_app();
    app.board.canbus.initialized = true;
    app.board.canbus.started = true;
    app.board.canbus.notification_active = true;
    app.state = STATE_CHARGE;
    fake_tick = 1000u;
    fake_can_error = HAL_CAN_ERROR_BOF;
    canbus_irq_handler();
    canbus_poll_errors(&app.board.canbus, &app);
    uint32_t first_recovery_tick = app.can_last_error_tick;
    fake_can_recover_status = HAL_ERROR;
    fake_tick += 5u;
    canbus_poll_errors(&app.board.canbus, &app);
    CHECK(app.can_busoff_fault == true);
    CHECK(app.can_recover_pending == true);
    CHECK(app.can_recover_count == 0u);
    CHECK(app.canbus_fault == true);
    CHECK(app.board.canbus.started == true);
    CHECK(app.board.canbus.notification_active == true);
    CHECK(app.can_last_error_tick == first_recovery_tick); /* No new error. */

    fake_can_recover_status = HAL_OK;
    fake_tick += 5u;
    canbus_poll_errors(&app.board.canbus, &app);
    CHECK(app.can_busoff_fault == false);
    CHECK(app.can_recover_pending == false);
    CHECK(app.can_recover_count == 1u);
    CHECK(app.canbus_fault == false);

    /* Three distinct short outages must all recover. */
    init_fake_app();
    app.board.canbus.initialized = true;
    app.board.canbus.started = true;
    app.board.canbus.notification_active = true;
    fake_can_recover_status = HAL_OK;
    fake_tick = 2000u;
    for(uint8_t event = 0u; event < 3u; event++)
    {
        fake_can_error = HAL_CAN_ERROR_BOF;
        canbus_irq_handler();
        canbus_poll_errors(&app.board.canbus, &app);
        CHECK(app.can_busoff_count == (uint32_t)event + 1u);
        fake_tick += AMS_CAN_BUSOFF_SAME_OUTAGE_MS;
        canbus_poll_errors(&app.board.canbus, &app);
        CHECK(!app.can_busoff_fault);
        CHECK(!app.board.canbus.tx_latched_inhibit);
    }
    CHECK(!app.can_recover_pending);
    CHECK(!app.can_busoff_hard_fault_latched);

    init_fake_app();
    app.board.canbus.initialized = true;
    app.board.canbus.started = true;
    app.board.canbus.notification_active = true;
    fake_tick = 5000u;
    fake_can_error = HAL_CAN_ERROR_RX_FOV0;
    canbus_irq_handler();
    canbus_poll_errors(&app.board.canbus, &app);
    CHECK(app.canbus_fault == true);
    CHECK(app.can_error_code == HAL_CAN_ERROR_RX_FOV0);
    CHECK(app.can_error_count == 1u);
    CHECK(app.can_last_error_tick == 5000u);
    CHECK(fake_can_error == HAL_CAN_ERROR_NONE);

    /* A second, identical controller error is still a new occurrence. Its
     * event must refresh the soft-fault age even though the error bits did not
     * change. */
    fake_tick = 5000u + (AMS_CAN_ERROR_SOFT_HOLD_MS / 2u);
    fake_can_error = HAL_CAN_ERROR_RX_FOV0;
    canbus_irq_handler();
    canbus_poll_errors(&app.board.canbus, &app);
    CHECK(app.can_error_code == HAL_CAN_ERROR_RX_FOV0);
    CHECK(app.can_error_count == 2u);
    CHECK(app.can_last_error_tick == fake_tick);
    CHECK(fake_can_error == HAL_CAN_ERROR_NONE);

    /* The first event's original hold deadline is no longer sufficient. */
    fake_tick = 5000u + AMS_CAN_ERROR_SOFT_HOLD_MS + 1u;
    canbus_poll_errors(&app.board.canbus, &app);
    CHECK(app.canbus_fault == true);

    fake_tick = 5000u + (AMS_CAN_ERROR_SOFT_HOLD_MS / 2u) +
                AMS_CAN_ERROR_SOFT_HOLD_MS + 1u;
    canbus_poll_errors(&app.board.canbus, &app);
    CHECK(app.canbus_fault == false);
}

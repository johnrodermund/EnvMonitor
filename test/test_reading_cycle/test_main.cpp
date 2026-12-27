#include <vector>
#include <unity.h>
#include "reading_cycle.h"
#include "../fake_host.h"

const unsigned long interval = 600000;
const unsigned long holdTimeout = 900000;
const unsigned long oneMeasurement = 35000;

void run(ReadingCycle &cycle, unsigned long &now, unsigned long duration, unsigned long step = 100) {
  unsigned long end = now + duration;
  while (now < end) {
    cycle.tick(now);
    now += step;
  }
}

//Runs until the cycle reaches `target`, at most `limit` ms
void runUntilStep(ReadingCycle &cycle, unsigned long &now, CycleStep target, unsigned long limit = 120000) {
  unsigned long end = now + limit;
  while (now < end && cycle.step() != target) {
    cycle.tick(now);
    now += 100;
  }
}

void setUp() {}
void tearDown() {}

void boot_takes_a_first_reading_and_records_it_complete() {
  FakeHost host;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;

  run(cycle, now, oneMeasurement);

  TEST_ASSERT_EQUAL_INT(1, host.recorded.size());
  TEST_ASSERT_FLOAT_WITHIN(0.001, 5.5, host.recorded[0].ph);
  TEST_ASSERT_EQUAL_FLOAT(400, host.recorded[0].ec);
  TEST_ASSERT_EQUAL_FLOAT(68, host.recorded[0].wt);
  TEST_ASSERT_EQUAL_STRING("t", host.recorded[0].timestamp.c_str());
}

//A device that keeps restarting must not power the pH probe on every boot
void boot_soon_after_a_reading_waits_out_the_interval() {
  FakeHost host;
  host.firstReadingIn = 200000;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 5000;

  run(cycle, now, 199000);
  TEST_ASSERT_TRUE(cycle.status() == CycleStatus::Idle);
  TEST_ASSERT_EQUAL_INT(0, host.nextSample);  //the probe was never read

  run(cycle, now, 2000 + oneMeasurement);
  TEST_ASSERT_EQUAL_INT(1, host.recorded.size());
  TEST_ASSERT_EQUAL_INT(1, host.firstReadingAsked);

  run(cycle, now, interval - 3000 - oneMeasurement);  //the next one follows at the normal interval
  TEST_ASSERT_EQUAL_INT(1, host.recorded.size());
  run(cycle, now, 5000 + oneMeasurement);
  TEST_ASSERT_EQUAL_INT(2, host.recorded.size());
}

void reading_requested_while_the_first_one_waits_runs_at_once() {
  FakeHost host;
  host.firstReadingIn = 200000;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;
  run(cycle, now, 1000);

  cycle.request(CycleCommand::TakeReading);
  run(cycle, now, oneMeasurement);

  TEST_ASSERT_EQUAL_INT(1, host.recorded.size());
}

//The host may wait seconds for the clock; a command sent meanwhile must not be lost
void command_during_the_boot_wait_is_kept() {
  FakeHost host;
  host.firstReadingIn = 200000;
  host.commandWhileWaiting = CycleCommand::Hold;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  host.watched = &cycle;
  unsigned long now = 0;

  run(cycle, now, 1000);

  TEST_ASSERT_TRUE(cycle.status() == CycleStatus::Holding);
  TEST_ASSERT_EQUAL_INT(0, host.recorded.size());
}

void time_until_next_reading_rules() {
  const long long T0 = 1800000000LL;
  TEST_ASSERT_EQUAL_UINT32(480000, msUntilNextReading(T0, T0 + 120, interval));
  TEST_ASSERT_EQUAL_UINT32(600000, msUntilNextReading(T0, T0, interval));
  TEST_ASSERT_EQUAL_UINT32(0, msUntilNextReading(T0, T0 + 600, interval));      //due now
  TEST_ASSERT_EQUAL_UINT32(0, msUntilNextReading(T0, T0 + 9000000, interval));  //long ago, past 32 bits of ms
  TEST_ASSERT_EQUAL_UINT32(0, msUntilNextReading(0, T0, interval));             //no last reading
  TEST_ASSERT_EQUAL_UINT32(0, msUntilNextReading(T0, 5000, interval));          //clock not set
  TEST_ASSERT_EQUAL_UINT32(0, msUntilNextReading(T0 + 60, T0, interval));       //a time ahead of the clock can't be right
}

void ph_probe_warms_up_before_sampling_and_powers_off_after() {
  FakeHost host;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;

  run(cycle, now, 10000);
  TEST_ASSERT_TRUE(host.phPower);
  TEST_ASSERT_TRUE(cycle.step() == CycleStep::Warmup);

  run(cycle, now, oneMeasurement - 10000);
  TEST_ASSERT_FALSE(host.phPower);
  TEST_ASSERT_EQUAL_INT(1, host.recorded.size());
  TEST_ASSERT_EQUAL_INT(20, cycle.lastPhSampleCount());
}

void reading_reports_ph_uncertainty_from_sample_spread() {
  FakeHost host;
  host.adcSamples = {2100, 2148};
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;

  run(cycle, now, oneMeasurement);

  TEST_ASSERT_FLOAT_WITHIN(0.001, 5.5, host.recorded[0].ph);
  TEST_ASSERT_FLOAT_WITHIN(0.001, 0.1475, host.recorded[0].phUncertainty);
}

void next_reading_waits_for_the_interval() {
  FakeHost host;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;

  run(cycle, now, 590000);
  TEST_ASSERT_EQUAL_INT(1, host.recorded.size());

  run(cycle, now, 50000);
  TEST_ASSERT_EQUAL_INT(2, host.recorded.size());
}

void interrupted_reading_records_nothing_and_powers_off() {
  FakeHost host;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;

  run(cycle, now, 5000);
  cycle.request(CycleCommand::Hold);
  run(cycle, now, oneMeasurement);

  TEST_ASSERT_EQUAL_INT(0, host.recorded.size());
  TEST_ASSERT_FALSE(host.phPower);
}

void status_turns_busy_as_soon_as_a_command_is_requested() {
  FakeHost host;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;
  run(cycle, now, oneMeasurement);
  TEST_ASSERT_TRUE(cycle.status() == CycleStatus::Idle);

  cycle.request(CycleCommand::TakeReading);

  TEST_ASSERT_TRUE(cycle.status() == CycleStatus::Busy);
}

void requested_reading_runs_without_waiting_for_the_interval() {
  FakeHost host;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;
  run(cycle, now, oneMeasurement);

  cycle.request(CycleCommand::TakeReading);
  run(cycle, now, oneMeasurement);

  TEST_ASSERT_EQUAL_INT(2, host.recorded.size());
}

void abandoned_hold_resumes_sampling() {
  FakeHost host;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;
  run(cycle, now, oneMeasurement);
  cycle.request(CycleCommand::Hold);

  run(cycle, now, holdTimeout - 1000);
  TEST_ASSERT_TRUE(cycle.status() == CycleStatus::Holding);

  run(cycle, now, 2000 + oneMeasurement);
  TEST_ASSERT_TRUE(cycle.status() != CycleStatus::Holding);
  TEST_ASSERT_EQUAL_INT(2, host.recorded.size());
}

void calibration_measures_both_buffers_then_saves_them() {
  FakeHost host;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;
  run(cycle, now, oneMeasurement);

  cycle.request(CycleCommand::Hold);
  host.adcSamples = {2400};
  cycle.request(CycleCommand::MeasurePh4);
  run(cycle, now, oneMeasurement);
  TEST_ASSERT_TRUE(cycle.status() == CycleStatus::Holding);

  host.adcSamples = {1900};
  cycle.request(CycleCommand::MeasurePh7);
  run(cycle, now, oneMeasurement);

  TEST_ASSERT_EQUAL_FLOAT(2400, host.savedPh4);
  TEST_ASSERT_EQUAL_FLOAT(1900, host.savedPh7);
  TEST_ASSERT_EQUAL_FLOAT(2400, cycle.ph4());
  TEST_ASSERT_EQUAL_FLOAT(1900, cycle.ph7());
  TEST_ASSERT_TRUE(cycle.status() == CycleStatus::Idle);
}

void abandoned_calibration_keeps_the_old_calibration() {
  FakeHost host;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;
  run(cycle, now, oneMeasurement);

  host.adcSamples = {2400};
  cycle.request(CycleCommand::MeasurePh4);
  run(cycle, now, oneMeasurement + holdTimeout + 1000);

  TEST_ASSERT_EQUAL_FLOAT(2368, cycle.ph4());
  TEST_ASSERT_EQUAL_FLOAT(0, host.savedPh4);
}

void manual_measurement_is_reported_but_not_recorded() {
  FakeHost host;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;
  run(cycle, now, oneMeasurement);

  cycle.request(CycleCommand::MeasureManual);
  run(cycle, now, oneMeasurement);

  TEST_ASSERT_EQUAL_INT(1, host.recorded.size());
  TEST_ASSERT_FLOAT_WITHIN(0.001, 5.5, cycle.manualReading().ph);
  TEST_ASSERT_EQUAL_FLOAT(400, cycle.manualReading().ec);
  TEST_ASSERT_EQUAL_FLOAT(68, cycle.manualReading().wt);
  TEST_ASSERT_TRUE(cycle.status() == CycleStatus::Idle);
}

void restart_waits_two_seconds_for_the_response() {
  FakeHost host;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;
  run(cycle, now, oneMeasurement);

  cycle.request(CycleCommand::Restart);
  run(cycle, now, 1500);
  TEST_ASSERT_FALSE(host.restarted);

  run(cycle, now, 1000);
  TEST_ASSERT_TRUE(host.restarted);
}

void wipe_clears_readings_before_restarting() {
  FakeHost host;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;
  run(cycle, now, oneMeasurement);

  cycle.request(CycleCommand::WipeAndRestart);
  run(cycle, now, 2500);

  TEST_ASSERT_TRUE(host.wiped);
  TEST_ASSERT_TRUE(host.restarted);
}

void scheduled_reading_gets_the_full_warmup_after_slow_ec_read() {
  FakeHost host;
  unsigned long now = 0;
  host.clock = &now;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  host.watched = &cycle;

  run(cycle, now, oneMeasurement + 3000);

  TEST_ASSERT_EQUAL_INT(1, host.recorded.size());
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(30000, host.firstSamplingAt - host.powerOnAt);
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(30000, cycle.lastWarmupMs());
  TEST_ASSERT_LESS_THAN_UINT32(30200, cycle.lastWarmupMs());
}

float drifts_forever(size_t index) {
  return 2300 - (float)index;
}

//Every 20th read is a full-scale glitch, so each 20-read window holds exactly one
float one_glitch_per_window(size_t index) {
  return index % 20 == 7 ? 4095 : 2124;
}

void warmup_is_fixed_even_while_the_board_drifts() {
  FakeHost host;
  host.adcByIndex = drifts_forever;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;

  run(cycle, now, oneMeasurement);

  TEST_ASSERT_EQUAL_INT(1, host.recorded.size());
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(30000, cycle.lastWarmupMs());
  TEST_ASSERT_LESS_THAN_UINT32(30200, cycle.lastWarmupMs());
  TEST_ASSERT_FALSE(host.phPower);
}

void warmup_window_means_are_kept_for_diagnostics() {
  FakeHost host;
  host.adcByIndex = drifts_forever;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;

  run(cycle, now, oneMeasurement);

  int windows = cycle.lastWarmupWindowCount();
  TEST_ASSERT_GREATER_OR_EQUAL_INT(13, windows);  //30 s of 2.1 s windows
  TEST_ASSERT_FLOAT_WITHIN(0.01, 2290.5, cycle.lastWarmupWindowMean(0));  //mean of reads 0-19
  TEST_ASSERT_FLOAT_WITHIN(0.01, 2270.5, cycle.lastWarmupWindowMean(1));
}

void a_glitch_read_does_not_move_the_reading() {
  FakeHost host;
  host.adcByIndex = one_glitch_per_window;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;

  run(cycle, now, oneMeasurement);

  TEST_ASSERT_EQUAL_INT(1, host.recorded.size());
  TEST_ASSERT_EQUAL_FLOAT(2124, cycle.lastPhAdc());
}

void ph_reads_stay_on_a_105_ms_grid() {
  FakeHost host;
  unsigned long now = 0;
  host.clock = &now;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);

  run(cycle, now, oneMeasurement + 3000, 1);

  //Warmup and sampling reads share one grid from the first read after power-on
  TEST_ASSERT_GREATER_THAN_INT(40, host.sampleTimes.size());
  for (size_t i = 1; i < host.sampleTimes.size(); i++) {
    TEST_ASSERT_EQUAL_UINT32(105, host.sampleTimes[i] - host.sampleTimes[i - 1]);
  }
}

void status_stays_busy_while_a_requested_reading_starts() {
  FakeHost host;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;
  run(cycle, now, oneMeasurement);
  host.watched = &cycle;

  cycle.request(CycleCommand::TakeReading);
  run(cycle, now, 100);

  TEST_ASSERT_FALSE(host.statusDuringHardware.empty());
  for (CycleStatus status : host.statusDuringHardware) {
    TEST_ASSERT_TRUE(status == CycleStatus::Busy);
  }
}

void status_stays_busy_while_a_held_measurement_starts() {
  FakeHost host;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;
  run(cycle, now, oneMeasurement);
  cycle.request(CycleCommand::Hold);
  run(cycle, now, 100);
  host.watched = &cycle;

  cycle.request(CycleCommand::MeasureManual);
  run(cycle, now, 300);

  TEST_ASSERT_FALSE(host.statusDuringHardware.empty());
  for (CycleStatus status : host.statusDuringHardware) {
    TEST_ASSERT_TRUE(status == CycleStatus::Busy);
  }
}

void last_ph_samples_and_average_are_kept_for_diagnostics() {
  FakeHost host;
  host.adcSamples = {2100, 2148};
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;

  run(cycle, now, oneMeasurement);

  TEST_ASSERT_EQUAL_FLOAT(2124, cycle.lastPhAdc());
  TEST_ASSERT_EQUAL_INT(20, cycle.lastPhSampleCount());
  TEST_ASSERT_EQUAL_FLOAT(2100, cycle.lastPhSample(0));
  TEST_ASSERT_EQUAL_FLOAT(2148, cycle.lastPhSample(1));
}

void ph_samples_are_spaced_so_the_adc_can_recover() {
  FakeHost host;
  unsigned long now = 0;
  host.clock = &now;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);

  run(cycle, now, oneMeasurement + 3000, 10);

  TEST_ASSERT_GREATER_THAN_INT(40, host.sampleTimes.size());
  for (size_t i = 1; i < host.sampleTimes.size(); i++) {
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(95, host.sampleTimes[i] - host.sampleTimes[i - 1]);
  }
}

void resume_ends_hold_without_a_reading() {
  FakeHost host;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;
  run(cycle, now, oneMeasurement);
  cycle.request(CycleCommand::Hold);
  run(cycle, now, 200);
  TEST_ASSERT_TRUE(cycle.status() == CycleStatus::Holding);
  size_t before = host.recorded.size();

  cycle.request(CycleCommand::Resume);
  run(cycle, now, 200);

  TEST_ASSERT_TRUE(cycle.status() == CycleStatus::Idle);
  TEST_ASSERT_TRUE(cycle.step() == CycleStep::Waiting);
  TEST_ASSERT_EQUAL_INT(before, host.recorded.size());
}

void resume_during_sampling_powers_off_and_discards() {
  FakeHost host;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;
  runUntilStep(cycle, now, CycleStep::Sampling);
  run(cycle, now, 500);
  TEST_ASSERT_TRUE(cycle.step() == CycleStep::Sampling);
  TEST_ASSERT_TRUE(host.phPower);

  cycle.request(CycleCommand::Resume);
  run(cycle, now, oneMeasurement);

  TEST_ASSERT_FALSE(host.phPower);
  TEST_ASSERT_EQUAL_INT(0, host.recorded.size());
  TEST_ASSERT_TRUE(cycle.step() == CycleStep::Waiting);
}

void step_and_progress_follow_the_reading() {
  FakeHost host;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;
  TEST_ASSERT_TRUE(cycle.step() == CycleStep::Waiting);
  TEST_ASSERT_TRUE(cycle.job() == CycleJob::Reading);

  cycle.tick(now);  //applies the pending reading, entering PowerOn
  now += 100;
  cycle.tick(now);  //PowerOn becomes Warmup
  unsigned long warmupBegan = now;
  TEST_ASSERT_TRUE(cycle.step() == CycleStep::Warmup);
  TEST_ASSERT_EQUAL_UINT32(0, cycle.warmupElapsed(now));

  run(cycle, now, 12000);
  TEST_ASSERT_TRUE(cycle.step() == CycleStep::Warmup);
  TEST_ASSERT_EQUAL_UINT32(now - warmupBegan, cycle.warmupElapsed(now));
  TEST_ASSERT_EQUAL_UINT32(30000, ReadingCycle::warmupMs());
  TEST_ASSERT_EQUAL_INT(20, ReadingCycle::sampleTotalCount());

  runUntilStep(cycle, now, CycleStep::Sampling);
  TEST_ASSERT_TRUE(cycle.step() == CycleStep::Sampling);
  TEST_ASSERT_EQUAL_UINT32(0, cycle.warmupElapsed(now));

  int last = 0;
  for (int i = 0; i < 40 && cycle.step() == CycleStep::Sampling; i++) {
    now += 100;
    cycle.tick(now);
    if (cycle.step() != CycleStep::Sampling) {
      break;
    }
    TEST_ASSERT_TRUE(cycle.samplesTaken() >= last);
    last = cycle.samplesTaken();
  }
  TEST_ASSERT_EQUAL_INT(20, last);
  now += 100;
  cycle.tick(now);
  TEST_ASSERT_EQUAL_INT(0, cycle.samplesTaken());
}

void ph4_ready_only_after_ph4_measurement() {
  FakeHost host;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;
  run(cycle, now, oneMeasurement);

  cycle.request(CycleCommand::Hold);
  run(cycle, now, 200);
  TEST_ASSERT_FALSE(cycle.ph4Ready());

  host.adcSamples = {2400};
  cycle.request(CycleCommand::MeasurePh4);
  run(cycle, now, oneMeasurement);
  TEST_ASSERT_TRUE(cycle.ph4Ready());
  TEST_ASSERT_EQUAL_FLOAT(2400, cycle.pendingPh4());

  cycle.request(CycleCommand::Resume);
  run(cycle, now, 200);
  TEST_ASSERT_FALSE(cycle.ph4Ready());
  TEST_ASSERT_EQUAL_FLOAT(2368, cycle.pendingPh4());
}

void manual_and_calibration_seq_increment() {
  FakeHost host;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;
  run(cycle, now, oneMeasurement);
  unsigned manual0 = cycle.manualSeq();
  unsigned cal0 = cycle.calibrationSeq();

  cycle.request(CycleCommand::MeasureManual);
  run(cycle, now, oneMeasurement);
  TEST_ASSERT_EQUAL_UINT32(manual0 + 1, cycle.manualSeq());
  TEST_ASSERT_EQUAL_UINT32(cal0, cycle.calibrationSeq());

  cycle.request(CycleCommand::Hold);
  cycle.request(CycleCommand::MeasurePh4);
  run(cycle, now, oneMeasurement);
  cycle.request(CycleCommand::MeasurePh7);
  run(cycle, now, oneMeasurement);
  TEST_ASSERT_EQUAL_UINT32(cal0 + 1, cycle.calibrationSeq());
  TEST_ASSERT_EQUAL_UINT32(manual0 + 1, cycle.manualSeq());
}

void warmup_elapsed_is_zero_when_now_is_before_warmup_start() {
  FakeHost host;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  cycle.tick(1000);  //applies the pending reading
  cycle.tick(1000);  //PowerOn becomes Warmup with warmupStart 1000
  TEST_ASSERT_TRUE(cycle.step() == CycleStep::Warmup);

  TEST_ASSERT_EQUAL_UINT32(0, cycle.warmupElapsed(999));
  TEST_ASSERT_EQUAL_UINT32(500, cycle.warmupElapsed(1500));
}

void ph7_without_a_measured_ph4_is_ignored() {
  FakeHost host;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;
  run(cycle, now, oneMeasurement);
  cycle.request(CycleCommand::Hold);
  run(cycle, now, 200);
  unsigned cal0 = cycle.calibrationSeq();

  host.adcSamples = {1900};
  cycle.request(CycleCommand::MeasurePh7);
  run(cycle, now, oneMeasurement);

  TEST_ASSERT_EQUAL_FLOAT(0, host.savedPh7);
  TEST_ASSERT_EQUAL_FLOAT(2368, cycle.ph4());
  TEST_ASSERT_EQUAL_UINT32(cal0, cycle.calibrationSeq());
  TEST_ASSERT_TRUE(cycle.status() == CycleStatus::Holding);
}

void ph4_ready_clears_on_hold_timeout_ph7_finish_and_new_ph4() {
  FakeHost host;
  ReadingCycle cycle(host, 2368, 1880, interval, holdTimeout);
  unsigned long now = 0;
  run(cycle, now, oneMeasurement);

  cycle.request(CycleCommand::MeasurePh4);
  run(cycle, now, oneMeasurement);
  TEST_ASSERT_TRUE(cycle.ph4Ready());
  run(cycle, now, holdTimeout + 1000);
  TEST_ASSERT_FALSE(cycle.ph4Ready());

  cycle.request(CycleCommand::MeasurePh4);
  run(cycle, now, oneMeasurement);
  TEST_ASSERT_TRUE(cycle.ph4Ready());
  cycle.request(CycleCommand::MeasurePh7);
  run(cycle, now, oneMeasurement);
  TEST_ASSERT_FALSE(cycle.ph4Ready());

  cycle.request(CycleCommand::MeasurePh4);
  run(cycle, now, 5000);
  TEST_ASSERT_FALSE(cycle.ph4Ready());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(boot_takes_a_first_reading_and_records_it_complete);
  RUN_TEST(boot_soon_after_a_reading_waits_out_the_interval);
  RUN_TEST(reading_requested_while_the_first_one_waits_runs_at_once);
  RUN_TEST(command_during_the_boot_wait_is_kept);
  RUN_TEST(time_until_next_reading_rules);
  RUN_TEST(ph_probe_warms_up_before_sampling_and_powers_off_after);
  RUN_TEST(reading_reports_ph_uncertainty_from_sample_spread);
  RUN_TEST(next_reading_waits_for_the_interval);
  RUN_TEST(interrupted_reading_records_nothing_and_powers_off);
  RUN_TEST(status_turns_busy_as_soon_as_a_command_is_requested);
  RUN_TEST(requested_reading_runs_without_waiting_for_the_interval);
  RUN_TEST(abandoned_hold_resumes_sampling);
  RUN_TEST(calibration_measures_both_buffers_then_saves_them);
  RUN_TEST(abandoned_calibration_keeps_the_old_calibration);
  RUN_TEST(manual_measurement_is_reported_but_not_recorded);
  RUN_TEST(restart_waits_two_seconds_for_the_response);
  RUN_TEST(wipe_clears_readings_before_restarting);
  RUN_TEST(scheduled_reading_gets_the_full_warmup_after_slow_ec_read);
  RUN_TEST(warmup_is_fixed_even_while_the_board_drifts);
  RUN_TEST(warmup_window_means_are_kept_for_diagnostics);
  RUN_TEST(a_glitch_read_does_not_move_the_reading);
  RUN_TEST(ph_reads_stay_on_a_105_ms_grid);
  RUN_TEST(status_stays_busy_while_a_requested_reading_starts);
  RUN_TEST(status_stays_busy_while_a_held_measurement_starts);
  RUN_TEST(last_ph_samples_and_average_are_kept_for_diagnostics);
  RUN_TEST(ph_samples_are_spaced_so_the_adc_can_recover);
  RUN_TEST(resume_ends_hold_without_a_reading);
  RUN_TEST(resume_during_sampling_powers_off_and_discards);
  RUN_TEST(step_and_progress_follow_the_reading);
  RUN_TEST(ph4_ready_only_after_ph4_measurement);
  RUN_TEST(manual_and_calibration_seq_increment);
  RUN_TEST(warmup_elapsed_is_zero_when_now_is_before_warmup_start);
  RUN_TEST(ph7_without_a_measured_ph4_is_ignored);
  RUN_TEST(ph4_ready_clears_on_hold_timeout_ph7_finish_and_new_ph4);
  return UNITY_END();
}

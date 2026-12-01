/**
 * @file test_can_profiles.cpp
 * @brief Host unit tests for multi-profile CAN bus decoding & OBD-II Mode 01 polling
 *        across NATIVE_1M, OBD2_500K, HALTECH_V2, and LINK_GENERIC profiles.
 */

#include <cassert>
#include <cstdio>
#include <cstring>
#include <set>
#include "mayo_state.h"

static void test_profile_metadata() {
    assert(mayo_can_profile_baudrate(MAYO_CAN_PROFILE_NATIVE_1M) == 1000000UL);
    assert(mayo_can_profile_baudrate(MAYO_CAN_PROFILE_OBD2_500K) == 500000UL);
    assert(mayo_can_profile_baudrate(MAYO_CAN_PROFILE_HALTECH_V2) == 1000000UL);
    assert(mayo_can_profile_baudrate(MAYO_CAN_PROFILE_LINK_GENERIC) == 1000000UL);
    assert(std::strcmp(mayo_can_profile_name(MAYO_CAN_PROFILE_OBD2_500K), "OBD2_500K") == 0);
}

static void test_native_1m_regression() {
    MayoStateStore store;
    store.setCanProfile(MAYO_CAN_PROFILE_NATIVE_1M, false);

    mayo_can_boost_air_t boost{};
    boost.boost_total_x10 = 425; // 42.5 PSI
    boost.boost_lp_x10    = 210; // 21.0 PSI
    boost.baro_kpa_x10    = 720; // 72.0 kPa
    boost.iat_f_x10       = 950; // 95.0 degF

    uint8_t buf[8]{};
    std::memcpy(buf, &boost, sizeof(boost));
    store.ingestCanFrame(MAYO_CAN_ID_BOOST_AIR, buf, 8, 1200);

    MayoTelemetrySnapshot snap = store.snapshot(1250);
    assert(snap.boost_air.boost_total_x10 == 425);
    assert(snap.peak_boost_total_x10 == 425);
    assert(snap.rx_frame_count == 1);
    assert(snap.active_alarm == MAYO_ALARM_NONE);
}

static void test_obd2_poller_and_decoder() {
    // 1. Verify poller visits all 4 fast + 8 slow PIDs cleanly
    uint8_t cursor = 0;
    std::set<uint8_t> seen;
    for (int i = 0; i < 40; ++i) {
        uint8_t pid = mayo_obd2_next_query_pid(&cursor);
        seen.insert(pid);
        uint8_t q[8]{};
        uint32_t tx_id = mayo_obd2_build_query_frame(pid, q);
        assert(tx_id == 0x7DFU);
        assert(q[0] == 0x02U && q[1] == 0x01U && q[2] == pid);
    }
    const uint8_t expected_pids[12] = { 0x0C, 0x0B, 0x0D, 0x24, 0x05, 0x0F, 0x5C, 0x33, 0x42, 0x0A, 0x44, 0x78 };
    for (uint8_t p : expected_pids) {
        assert(seen.count(p) == 1);
    }

    // 2. Verify Mode 01 response decoding through MayoStateStore
    MayoStateStore store;
    store.setCanProfile(MAYO_CAN_PROFILE_OBD2_500K, false);

    // Baro = 100 kPa (PID 0x33)
    const uint8_t f_baro[8] = { 0x03, 0x41, 0x33, 100, 0xAA, 0xAA, 0xAA, 0xAA };
    store.ingestCanFrame(0x7E8U, f_baro, 8, 500);

    // MAP = 238 kPa abs -> 138 kPa gauge -> 138 * 1.45 = 200 -> 20.0 PSI (PID 0x0B)
    const uint8_t f_map[8]  = { 0x03, 0x41, 0x0B, 238, 0xAA, 0xAA, 0xAA, 0xAA };
    store.ingestCanFrame(0x7E8U, f_map, 8, 510);

    // RPM = 4250 -> raw = 17000 = 0x4268 (PID 0x0C)
    const uint8_t f_rpm[8]  = { 0x04, 0x41, 0x0C, 0x42, 0x68, 0xAA, 0xAA, 0xAA };
    store.ingestCanFrame(0x7E8U, f_rpm, 8, 520);

    // Coolant = 90 degC -> A = 130 -> 194 degF (PID 0x05)
    const uint8_t f_clt[8]  = { 0x03, 0x41, 0x05, 130, 0xAA, 0xAA, 0xAA, 0xAA };
    store.ingestCanFrame(0x7E8U, f_clt, 8, 530);

    // IAT = 35 degC -> A = 75 -> 95.0 degF (950) (PID 0x0F)
    const uint8_t f_iat[8]  = { 0x03, 0x41, 0x0F, 75, 0xAA, 0xAA, 0xAA, 0xAA };
    store.ingestCanFrame(0x7E8U, f_iat, 8, 540);

    // Oil Temp = 105 degC -> A = 145 -> 221 degF (PID 0x5C)
    const uint8_t f_oil[8]  = { 0x03, 0x41, 0x5C, 145, 0xAA, 0xAA, 0xAA, 0xAA };
    store.ingestCanFrame(0x7E8U, f_oil, 8, 550);

    // Speed = 120 km/h -> 74.5 MPH (745) (PID 0x0D)
    const uint8_t f_spd[8]  = { 0x03, 0x41, 0x0D, 120, 0xAA, 0xAA, 0xAA, 0xAA };
    store.ingestCanFrame(0x7E8U, f_spd, 8, 560);

    // Wideband O2 Lambda = 0.850 -> raw = 0.85 * 32768 = 27853 = 0x6CCD (PID 0x24)
    const uint8_t f_o2[8]   = { 0x04, 0x41, 0x24, 0x6C, 0xCD, 0xAA, 0xAA, 0xAA };
    store.ingestCanFrame(0x7EAU, f_o2, 8, 570);

    // Voltage = 14150 mV = 0x3746 (PID 0x42)
    const uint8_t f_vbat[8] = { 0x04, 0x41, 0x42, 0x37, 0x46, 0xAA, 0xAA, 0xAA };
    store.ingestCanFrame(0x7E8U, f_vbat, 8, 580);

    // EGT Bank 1 = 800.0 degC -> raw = (800 + 40)*10 = 8400 = 0x20D0 -> 1472 degF (PID 0x78)
    const uint8_t f_egt[8]  = { 0x05, 0x41, 0x78, 0x01, 0x20, 0xD0, 0xAA, 0xAA };
    store.ingestCanFrame(0x7E8U, f_egt, 8, 590);

    // Reject negative / invalid Mode 01 frames
    const uint8_t f_neg[8]  = { 0x03, 0x7F, 0x01, 0x11, 0x00, 0x00, 0x00, 0x00 };
    store.ingestCanFrame(0x7E8U, f_neg, 8, 595);

    MayoTelemetrySnapshot snap = store.snapshot(600);
    assert(snap.boost_air.baro_kpa_x10 == 1000);
    assert(snap.boost_air.boost_total_x10 == 200);
    assert(snap.peak_boost_total_x10 == 200);
    assert(snap.egt_rpm.rpm == 4250);
    assert(snap.peak_rpm == 4250);
    assert(snap.vitals.coolant_f == 194);
    assert(snap.boost_air.iat_f_x10 == 950);
    assert(snap.vitals.oil_temp_f == 221);
    assert(snap.drivetrain.speed_mph_x10 == 745);
    assert(snap.fuel.lambda_x1000 == 850);
    assert(snap.vitals.batt_mv == 14150);
    assert(snap.egt_rpm.egt_hp_f == 1472);
    assert(snap.rx_frame_count == 10);
}

static void test_haltech_v2_decoder() {
    MayoStateStore store;
    store.setCanProfile(MAYO_CAN_PROFILE_HALTECH_V2, false);

    // 0x372: Batt 13.9V (139), Baro 100.0 kPa (1000)
    const uint8_t f372[8] = { 0x00, 139, 0, 0, 0, 0, 0x03, 0xE8 };
    store.ingestCanFrame(0x372U, f372, 8, 100);

    // 0x360: RPM 5200 (0x1450), MAP 250.0 kPa (2500 = 0x09C4) -> 150.0 kPa gauge -> 21.8 PSI (218)
    const uint8_t f360[8] = { 0x14, 0x50, 0x09, 0xC4, 0x03, 0xE8, 0, 0 };
    store.ingestCanFrame(0x360U, f360, 8, 110);

    // 0x361: Fuel 401.3 kPa abs (4013 = 0x0FAD -> 300 kPa g -> 43.5 PSI = 435), Oil 501.3 kPa abs (5013 = 0x1395 -> 400 kPa g -> 58.0 PSI = 580)
    const uint8_t f361[8] = { 0x0F, 0xAD, 0x13, 0x95, 0, 0, 0, 0 };
    store.ingestCanFrame(0x361U, f361, 8, 120);

    // 0x368: Lambda 0.820 (820 = 0x0334)
    const uint8_t f368[8] = { 0x03, 0x34, 0, 0, 0, 0, 0, 0 };
    store.ingestCanFrame(0x368U, f368, 8, 130);

    // 0x370: Speed 160.0 km/h (1600 = 0x0640 -> 99.4 MPH = 994), Gear 4
    const uint8_t f370[8] = { 0x06, 0x40, 0, 0, 0, 0, 0x00, 0x04 };
    store.ingestCanFrame(0x370U, f370, 8, 140);

    // 0x373: EGT1 = 1073.1 K (800C = 1472F, 10731 = 0x29EB)
    const uint8_t f373[8] = { 0x29, 0xEB, 0x29, 0xEB, 0, 0, 0, 0 };
    store.ingestCanFrame(0x373U, f373, 8, 150);

    // 0x3E0: CLT 90C (3631 = 0x0E2F -> 194F), IAT 30C (3031 = 0x0BD7 -> 86F), Fuel 25C (2981 = 0x0BA5 -> 77F), Oil 100C (3731 = 0x0E93 -> 212F)
    const uint8_t f3e0[8] = { 0x0E, 0x2F, 0x0B, 0xD7, 0x0B, 0xA5, 0x0E, 0x93 };
    store.ingestCanFrame(0x3E0U, f3e0, 8, 160);

    MayoTelemetrySnapshot snap = store.snapshot(200);
    assert(snap.vitals.batt_mv == 13900);
    assert(snap.boost_air.baro_kpa_x10 == 1000);
    assert(snap.egt_rpm.rpm == 5200);
    assert(snap.boost_air.boost_total_x10 == 218);
    assert(snap.fuel.tandem_psi_x10 == 435);
    assert(snap.vitals.oil_psi_x10 == 580);
    assert(snap.fuel.lambda_x1000 == 820);
    assert(snap.drivetrain.speed_mph_x10 == 994);
    assert(snap.drivetrain.gear == MAYO_GEAR_4);
    assert(snap.egt_rpm.egt_hp_f == 1472);
    assert(snap.vitals.coolant_f == 194);
    assert(snap.vitals.oil_temp_f == 212);
    assert(snap.rx_frame_count == 7);
}

static void test_link_generic_decoder() {
    MayoStateStore store;
    store.setCanProfile(MAYO_CAN_PROFILE_LINK_GENERIC, false);

    // 0x5F0 LE: RPM=4800 (0x12C0), MAP=220 kPa (0x00DC), MGP=120 kPa (0x0078 -> 17.4 PSI = 174), TPS=85.0% (850)
    const uint8_t f5f0[8] = { 0xC0, 0x12, 0xDC, 0x00, 0x78, 0x00, 0x52, 0x03 };
    store.ingestCanFrame(0x5F0U, f5f0, 8, 100);

    // 0x5F1 LE: ECT=88C (0x0058 -> 190F), IAT=32C (0x0020 -> 89.6F=896), Batt=14.10V (1410=0x0582), Baro=101 kPa (0x0065)
    const uint8_t f5f1[8] = { 0x58, 0x00, 0x20, 0x00, 0x82, 0x05, 0x65, 0x00 };
    store.ingestCanFrame(0x5F1U, f5f1, 8, 110);

    // 0x5F2 LE: Oil=400 kPa (0x0190 -> 58.0 PSI=580), OilT=102C (0x0066 -> 216F), Fuel=350 kPa (0x015E -> 50.8 PSI=508), Lambda=0.790 (0x0316)
    const uint8_t f5f2[8] = { 0x90, 0x01, 0x66, 0x00, 0x5E, 0x01, 0x16, 0x03 };
    store.ingestCanFrame(0x5F2U, f5f2, 8, 120);

    // 0x5F3 LE: Speed=100.0 km/h (1000=0x03E8 -> 62.1 MPH=621), Gear=3 (0x0003), EGT1=760C (0x02F8 -> 1400F), EGT2=700C (0x02BC -> 1292F)
    const uint8_t f5f3[8] = { 0xE8, 0x03, 0x03, 0x00, 0xF8, 0x02, 0xBC, 0x02 };
    store.ingestCanFrame(0x5F3U, f5f3, 8, 130);

    MayoTelemetrySnapshot snap = store.snapshot(200);
    assert(snap.egt_rpm.rpm == 4800);
    assert(snap.boost_air.boost_total_x10 == 174);
    assert(snap.vitals.coolant_f == 190);
    assert(snap.boost_air.iat_f_x10 == 896);
    assert(snap.vitals.batt_mv == 14100);
    assert(snap.vitals.oil_psi_x10 == 580);
    assert(snap.vitals.oil_temp_f == 216);
    assert(snap.fuel.tandem_psi_x10 == 508);
    assert(snap.fuel.lambda_x1000 == 790);
    assert(snap.drivetrain.speed_mph_x10 == 621);
    assert(snap.drivetrain.gear == MAYO_GEAR_3);
    assert(snap.egt_rpm.egt_hp_f == 1400);
    assert(snap.egt_rpm.egt_lp_f == 1292);
    assert(snap.rx_frame_count == 4);
}

int main() {
    test_profile_metadata();
    test_native_1m_regression();
    test_obd2_poller_and_decoder();
    test_haltech_v2_decoder();
    test_link_generic_decoder();
    std::printf("All CAN profile unit tests passed!\n");
    return 0;
}

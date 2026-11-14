/*
  Host test of MobaBus (runs on the PC, no board needed): make test

  The Arduino functions are replaced by the stubs in extras/test/stub: the time
  (fakeMillis), the pins (pinLevel) and the EEPROM are simulated, wdt_enable()
  throws Rebooted instead of resetting. FakeBus delivers packets like a CAN interface.
*/
#include "MobaBus.h"
#include <deque>
uint32_t fakeMillis = 1000; int pinLevel[100]; int pinWrites[100]; SerialStub Serial; EEPROMClass EEPROM;
int fails = 0;
#define CHECK(c, ...) do{ if(!(c)){ printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } }while(0)
const int PROG = 26, LED = 27;

struct FakeBus : MobaBus_Interface {
  std::deque<MobaBus_Packet> rx; int sent = 0;
  bool begin(){ return true; }
  bool Send(MobaDevType, uint16_t, uint8_t, MobaCmd, uint8_t, uint8_t*){ sent++; return true; }
  bool Receive(MobaBus_Packet &p){ if(rx.empty()) return false; p = rx.front(); rx.pop_front(); return true; }
  void push(MobaDevType t, uint16_t a, MobaCmd c){ MobaBus_Packet p; p.meta.type = t; p.meta.address = a; p.meta.port = 0; p.meta.cmd = c; rx.push_back(p); }
};
struct TestModule : MobaBus_Module {
  MobaDevType t; uint8_t typeId; int loops = 0;
  TestModule(MobaDevType t, uint8_t id): t(t), typeId(id) {}
  bool begin(){ init("Test", t, typeId, 4); return true; }
  void loop(){ loops++; }
  void processPkg(MobaBus_Packet*){}
};
static void run(MobaBus &mb, uint32_t ms, uint32_t step = 10){ for(uint32_t t = 0; t < ms; t += step){ fakeMillis += step; mb.loop(); } }

int main(){
  memset(EEPROM.mem, 0xAA, sizeof(EEPROM.mem));
  pinLevel[PROG] = HIGH;
  // module 0 already has an address in the EEPROM (type id 5, address 40)
  const uint16_t start = 1000;
  EEPROM.mem[start] = 21; EEPROM.mem[start + 1] = 5; uint16_t a40 = 40; memcpy(&EEPROM.mem[start + 2], &a40, 2);
  for(int i = start + 1 + 16; i < start + 1 + 160; i++) EEPROM.mem[i] = 0;   // the other slots are empty

  MobaBus mb(start, PROG, LED); FakeBus bus;
  TestModule m0(ACCESSORIE, 5), m1(ACCESSORIE, 6), m2(FEEDBACK, 7);
  mb.begin(); mb.attachInterface(&bus);
  // with the old code the second attach never returned
  CHECK(mb.attachModule(&m0) == 0 && mb.attachModule(&m1) == 1 && mb.attachModule(&m2) == 2, "attach does not block");
  CHECK(m0.initialized() && m0.address() == 40, "stored address loaded");
  CHECK(!m1.initialized() && !m2.initialized() && mb.addressing(), "m1/m2 wait for an address");

  run(mb, 2000);
  CHECK(m0.loops > 0, "the addressed module works while the others wait (%d loops)", m0.loops);
  int w = pinWrites[LED]; run(mb, 1000);
  CHECK(pinWrites[LED] - w == 2, "accessory blinks every 500ms (%d toggles/s)", pinWrites[LED] - w);

  bus.push(ACCESSORIE, 17, SET); run(mb, 50);
  CHECK(!m1.initialized(), "SET without programming mode is ignored");

  pinLevel[PROG] = LOW; run(mb, 5200); pinLevel[PROG] = HIGH; run(mb, 100);
  CHECK(Serial.out.find("Wait for Address") != std::string::npos, "5s press starts the programming mode");
  bus.push(FEEDBACK, 99, SET); run(mb, 50);
  CHECK(!m1.initialized(), "packet of another module type is ignored");
  bus.push(ACCESSORIE, 17, SET); run(mb, 50);
  CHECK(m1.initialized() && m1.address() == 17, "m1 addressed with 17");
  int16_t e1 = mb.getEEPROMAddress(1); uint16_t stored; memcpy(&stored, &EEPROM.mem[e1 + 1], 2);
  CHECK(EEPROM.mem[e1] == 6 && stored == 17, "m1 stored in its EEPROM slot");
  CHECK(mb.addressing() && !m2.initialized(), "next module (m2) is addressed now");
  w = pinWrites[LED]; run(mb, 2000);
  CHECK(pinWrites[LED] - w == 2, "feedback blinks every 1000ms (%d toggles/2s)", pinWrites[LED] - w);

  // programming mode ends after 30s without a packet
  pinLevel[PROG] = LOW; run(mb, 5200); pinLevel[PROG] = HIGH; run(mb, 31000, 100);
  CHECK(Serial.out.find("Exit progmode") != std::string::npos, "programming mode times out");
  bus.push(FEEDBACK, 33, SET); run(mb, 50);
  CHECK(!m2.initialized(), "after the timeout SET is ignored again");

  // 10s press erases only the MobaBus storage
  bool rebooted = false;
  pinLevel[PROG] = LOW;
  try { run(mb, 11000, 100); } catch(Rebooted&){ rebooted = true; }
  pinLevel[PROG] = HIGH;
  CHECK(rebooted, "10s press reboots");
  bool zero = true; for(int i = start; i < start + MOBABUS_EEPROM_SIZE; i++) if(EEPROM.mem[i] != 0) zero = false;
  CHECK(zero, "MobaBus storage erased");
  CHECK(EEPROM.mem[start - 1] == 0xAA && EEPROM.mem[start + MOBABUS_EEPROM_SIZE] == 0xAA && EEPROM.mem[0] == 0xAA && EEPROM.mem[4095] == 0xAA,
        "rest of the EEPROM untouched");

  // a pin that is LOW from the start never resets
  { pinLevel[PROG] = LOW; MobaBus stuck(2000, PROG, LED); stuck.begin(); bool rb = false;
    try { run(stuck, 30000, 100); } catch(Rebooted&){ rb = true; }
    CHECK(!rb, "stuck LOW pin is ignored");
    pinLevel[PROG] = HIGH; run(stuck, 200, 100); pinLevel[PROG] = LOW;
    try { run(stuck, 11000, 100); } catch(Rebooted&){ rb = true; }
    CHECK(rb, "after one release the button works"); }

  // without EEPROM: no pins, no EEPROM writes, detach does not write to the end
  { int before = EEPROM.writes, oor = EEPROM.outOfRange; pinLevel[0] = LOW;
    MobaBus noEeprom; noEeprom.begin(); TestModule m(ACCESSORIE, 8); noEeprom.attachModule(&m);
    bool rb = false; try { run(noEeprom, 12000, 100); } catch(Rebooted&){ rb = true; }
    noEeprom.dettachModule(&m);
    CHECK(!rb && EEPROM.writes == before && EEPROM.outOfRange == oor, "no EEPROM use without storage (writes %d, out of range %d)", EEPROM.writes - before, EEPROM.outOfRange - oor); }

  // sendPkg reports failed interfaces
  { struct Failing : FakeBus { bool Send(MobaDevType, uint16_t, uint8_t, MobaCmd, uint8_t, uint8_t*){ return false; } } bad;
    MobaBus x; x.attachInterface(&bus); x.attachInterface(&bad); uint8_t d = 0;
    CHECK(x.sendPkg(ACCESSORIE, 5, SET, 1, &d) == 1, "one failed interface reported"); }

  printf("%s (%d failures)\n", fails ? "FAILED" : "all MobaBus tests passed", fails);
  return fails != 0;
}

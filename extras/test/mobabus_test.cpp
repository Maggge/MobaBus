/*
  Host test of MobaBus (runs on the PC, no board needed): make test

  The Arduino functions are replaced by the stubs in extras/test/stub: the time
  (fakeMillis), the pins (pinLevel) and the EEPROM are simulated, wdt_enable()
  throws Rebooted instead of resetting. FakeBus delivers packets like a CAN interface.
*/
//the tests look at internal state (servo writes, PCA channels)
#define private public
#define protected public
#include "MobaBus.h"
#include "MobaBus_Standard_IO.h"
#include "MobaBus_Servo.h"
#include "MobaBus_ServoPCA.h"
#include "MobaBus_PCA9685.h"
#include "MobaBus_House.h"
#include "MobaBus_Flicker.h"
#include "MobaBus_Blink.h"
#include "MobaBus_UART.h"
#undef private
#undef protected
#include <deque>
#include <algorithm>
uint32_t fakeMillis = 1000; int pinLevel[100]; int pinWrites[100]; int pinPwm[100]; int pwmWrites[100]; int badPin = 0;
SerialStub Serial; EEPROMClass EEPROM; TwoWire Wire; std::mt19937 rng(42);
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


static void press(MobaBus &mb, uint32_t ms){ pinLevel[PROG] = LOW; run(mb, ms); pinLevel[PROG] = HIGH; run(mb, 100); }

// a module with an address from the sketch needs no button, the sketch wins over the EEPROM
static void testSketchAddress(){
  memset(EEPROM.mem, 0, sizeof(EEPROM.mem)); pinLevel[PROG] = HIGH;
  MobaBus mb(200, PROG, LED); mb.begin();
  TestModule m(ACCESSORIE, 9); m.setAddress(500);
  int16_t slot = mb.getEEPROMAddress(0);
  EEPROM.mem[slot] = 9; uint16_t old = 77; memcpy(&EEPROM.mem[slot + 1], &old, 2);   //old address in the EEPROM
  mb.attachModule(&m);
  CHECK(m.initialized() && m.address() == 500 && !mb.addressing(), "sketch address used at once");
  uint16_t stored; memcpy(&stored, &EEPROM.mem[slot + 1], 2);
  CHECK(stored == 500, "sketch address written to the slot (%d)", stored);
  MobaBus noEeprom; noEeprom.begin(); TestModule m2(ACCESSORIE, 9); m2.setAddress(501);
  noEeprom.attachModule(&m2);
  CHECK(m2.initialized() && m2.address() == 501, "sketch address without EEPROM");
}

// the station sends, the local module switches and its INFO comes back to the station
static void testLocalDelivery(){
  memset(EEPROM.mem, 0, sizeof(EEPROM.mem));
  MobaBus mb; FakeBus bus; mb.begin(); mb.attachInterface(&bus);
  MobaBus_Output out(30, false); out.setAddress(700); mb.attachModule(&out);
  MobaBus_Packet p; while(mb.loop(&p)){}     //INFO of addressed()
  bus.sent = 0;
  uint8_t d[2] = {1, 1};
  mb.sendPkg(ACCESSORIE, 700, SET, 2, d);
  CHECK(bus.sent == 1, "SET goes out on the bus once");
  bool gotSet = false, gotInfo = false; int n = 0;
  while(mb.loop(&p) && n++ < 10){
    if(p.meta.cmd == SET && p.busId == MOBABUS_LOCAL) gotSet = true;
    if(p.meta.cmd == INFO && p.meta.address == 700 && p.data[0] == 1) gotInfo = true;
  }
  CHECK(pinLevel[30] == HIGH, "local output switched");
  CHECK(gotSet && gotInfo, "local SET and INFO returned to the sketch (set %d info %d)", gotSet, gotInfo);
  CHECK(bus.sent == 2, "INFO also on the bus, nothing repeated (%d sent)", bus.sent);
  // packets from the bus are routed and processed, not sent back to their bus
  bus.sent = 0; bus.push(ACCESSORIE, 700, SET); bus.rx.back().len = 2; bus.rx.back().data[0] = 0; bus.rx.back().data[1] = 1;
  n = 0; while(mb.loop(&p) && n++ < 10){}
  CHECK(pinLevel[30] == LOW, "bus SET reaches the module");
  CHECK(bus.sent == 1, "only the INFO answer goes back on the bus (%d)", bus.sent);
  // the queue takes everything the interface has
  for(int i = 0; i < 5; i++) bus.push(FEEDBACK, 10 + i, INFO);
  int got = 0; n = 0; while(n++ < 20){ if(mb.loop(&p) && p.meta.type == FEEDBACK) got++; }
  CHECK(got == 5, "5 queued packets delivered (%d)", got);
}

static void testInterfaceAttach(){
  struct Dead : FakeBus { bool begin(){ return false; } } dead;
  MobaBus mb; CHECK(mb.attachInterface(&dead) == 254, "interface without hardware is not attached");
  MobaBus_Packet p; CHECK(!mb.loop(&p), "no packets from it");
}

// EEPROM without button and LED: every pin of a Nano is used, the addresses come from the sketch
static void testNoPins(){
  memset(EEPROM.mem, 0, sizeof(EEPROM.mem)); badPin = 0;
  { MobaBus mb(800, MOBABUS_NO_PIN, MOBABUS_NO_PIN); mb.begin(); MobaBus_Servo s(32, 70, 110, 200, 100); s.setAddress(730);
    mb.attachModule(&s); s.setTurnout(true, true);
    CHECK(s.writeCV(33, 60) == CV_OK, "CV written without button and LED");
    bool rb = false; try { run(mb, 12000, 100); } catch(Rebooted&){ rb = true; }
    CHECK(!rb, "no reset without a button"); }
  { MobaBus mb(800, MOBABUS_NO_PIN, MOBABUS_NO_PIN); mb.begin(); MobaBus_Servo s(32, 70, 110, 200, 100); s.setAddress(730);
    mb.attachModule(&s); uint8_t v = 0; s.readCV(33, v);
    CHECK(s.servo.writes[0] == 110 && v == 60, "position and CV survive the restart (%d, CV33 = %d)", s.servo.writes[0], v); }
  CHECK(badPin == 0, "MOBABUS_NO_PIN is never used as a pin (%d accesses)", badPin);

  // the CV area belongs to the module type: another module in the slot (changed sketch)
  // does not take over the CVs and the CV address of the servo
  { MobaBus mb(800, MOBABUS_NO_PIN, MOBABUS_NO_PIN); mb.begin(); MobaBus_Servo s(32, 70, 110, 200, 100); s.setAddress(730);
    mb.attachModule(&s); s.writeCV(34, 1); s.writeCV(1, 0xD2); s.writeCV(9, 0x04);
    CHECK(s.address() == 1234, "servo moved to 1234 by CV"); }
  uint8_t sketchCV = 0, cv = 0;
  { MobaBus plain; plain.begin(); MobaBus_Flicker f(MobaBus_LightOutput(5)); f.setAddress(740); plain.attachModule(&f); f.readCV(34, sketchCV); }
  { MobaBus mb(800, MOBABUS_NO_PIN, MOBABUS_NO_PIN); mb.begin(); MobaBus_Flicker f(MobaBus_LightOutput(5)); f.setAddress(740);
    mb.attachModule(&f); f.readCV(34, cv);
    CHECK(f.address() == 740 && cv == sketchCV, "other module type ignores the old CVs (address %d, CV34 %d/%d)", f.address(), cv, sketchCV);
    CHECK(f.writeCV(33, 77) == CV_OK, "the new module writes its own CV"); }
  { MobaBus mb(800, MOBABUS_NO_PIN, MOBABUS_NO_PIN); mb.begin(); MobaBus_Flicker f(MobaBus_LightOutput(5)); f.setAddress(740);
    mb.attachModule(&f); f.readCV(33, cv); uint8_t mode = 9; f.readCV(34, mode);
    CHECK(cv == 77 && mode == sketchCV && f.address() == 740, "and keeps it over a restart (CV33 %d, CV34 %d)", cv, mode); }
}

// state survives a restart: output and servo
static void testStateRestore(){
  memset(EEPROM.mem, 0, sizeof(EEPROM.mem)); pinLevel[PROG] = HIGH;
  { MobaBus mb(300, PROG, LED); mb.begin(); MobaBus_Output o(31, false); o.setAddress(710); mb.attachModule(&o);
    o.setTurnout(true); }
  pinLevel[31] = LOW;
  { MobaBus mb(300, PROG, LED); mb.begin(); MobaBus_Output o(31, false); o.setAddress(710); mb.attachModule(&o);
    CHECK(pinLevel[31] == HIGH, "output is on again after the restart"); }
  // servo: never to 0 degrees, starts at the saved position, the deactivate command does not stop it
  memset(EEPROM.mem, 0, sizeof(EEPROM.mem));
  { MobaBus mb(300, PROG, LED); mb.begin(); MobaBus_Servo s(32, 70, 110, 200, 100); s.setAddress(720); mb.attachModule(&s);
    CHECK(!s.servo.writes.empty() && s.servo.writes[0] == 70, "servo starts at angle0 without saved position (%d)", s.servo.writes.empty() ? -1 : s.servo.writes[0]);
    bool zero = false; run(mb, 500); for(int a: s.servo.writes) if(a == 0) zero = true;
    CHECK(!zero, "servo never runs to 0 degrees");
    s.setTurnout(true, true); s.setTurnout(true, false);    //activate, deactivate right after
    run(mb, 3000);
    CHECK(s.servo.writes.back() == 110, "deactivate does not stop the move (at %d)", s.servo.writes.back());
    CHECK(!s.servo.attached(), "signal off after autoPowerOff"); }
  { MobaBus mb(300, PROG, LED); mb.begin(); MobaBus_Servo s(32, 70, 110, 200, 100); s.setAddress(720); mb.attachModule(&s);
    CHECK(s.servo.writes[0] == 110, "servo starts at the saved position 1 (%d)", s.servo.writes[0]); }
}

static void testServoPCA(){
  memset(EEPROM.mem, 0, sizeof(EEPROM.mem));
  MobaBus mb; mb.begin();
  MobaBus_ServoPCA pca(70, 110, 255, 100);      //constructor without I2C address
  pca.setAddress(800); mb.attachModule(&pca);
  CHECK(pca.servoBoard.addr == 0x40 && pca.servoBoard.begins == 1, "default address 0x40 initialized");
  CHECK(pca.servoBoard.writes.empty(), "begin() does not move all servos at once");
  run(mb, 100);
  size_t early = pca.servoBoard.writes.size();
  run(mb, 400);
  CHECK(early > 0 && early < 16 && pca.servoBoard.writes.size() >= 16, "servos start one after another (%zu after 100 ms)", early);
  uint8_t d[2] = {1, 1}; mb.sendPkg(ACCESSORIE, 805, SET, 2, d); run(mb, 2000);
  CHECK(pca.positions == (1 << 5), "channel 5 switched (%04x)", pca.positions);
}

static void testHouse(){
  memset(EEPROM.mem, 0, sizeof(EEPROM.mem)); memset(pwmWrites, 0, sizeof(pwmWrites));
  MobaBus mb(400, PROG, LED); mb.begin();
  MobaBus_House h(MobaBus_LightOutput(40));
  h.addRoom(MobaBus_LightOutput(41)); h.addRoom(MobaBus_LightOutput(42)); h.addRoom(MobaBus_LightOutput(44), ROOM_TV);
  h.setRoomTimes(2, 4, 2, 4); h.setSwitchTimes(5, 10); h.setAddress(900); mb.attachModule(&h);
  CHECK(pinLevel[40] == LOW && pinLevel[41] == LOW, "house starts dark");
  uint8_t on[2] = {1, 1}; mb.sendPkg(ACCESSORIE, 900, SET, 2, on); run(mb, 50);
  CHECK(pinLevel[40] == HIGH, "permanent light on at once");
  int lit = 0; for(int t = 0; t < 60; t++){ run(mb, 100); lit = (pinLevel[41] || pinLevel[42] || pinLevel[44]) ? lit + 1 : lit; }
  CHECK(lit > 0, "rooms come on within the startup time");
  int toggles41 = pinWrites[41]; run(mb, 60000);
  CHECK(pinWrites[41] - toggles41 >= 10, "rooms switch at random times (%d changes in 60 s)", pinWrites[41] - toggles41);
  CHECK(pwmWrites[44] > 50, "TV flickers (%d levels)", pwmWrites[44]);
  // off: rooms go dark spread over 10 s, permanent light last
  while(!(pinLevel[41] || pinLevel[42])) run(mb, 100);    //wait until a room is lit
  uint8_t off[2] = {0, 1}; mb.sendPkg(ACCESSORIE, 900, SET, 2, off); run(mb, 50);
  CHECK(pinLevel[40] == HIGH, "permanent light stays on while switching off");
  run(mb, 10500);
  CHECK(pinLevel[40] == LOW && pinLevel[41] == LOW && pinLevel[42] == LOW && pinPwm[44] == 0, "all dark after the shutdown time");
  run(mb, 30000);
  CHECK(pinLevel[41] == LOW && pinLevel[42] == LOW, "no room comes on while the house is off");
  // on/off survives a restart
  mb.sendPkg(ACCESSORIE, 900, SET, 2, on); run(mb, 50);
  { MobaBus mb2(400, PROG, LED); mb2.begin(); MobaBus_House h2(MobaBus_LightOutput(45)); h2.setAddress(900);
    pinLevel[45] = LOW; mb2.attachModule(&h2);
    CHECK(h2.isOn() && pinLevel[45] == HIGH, "house is on again after the restart"); }
}

static void testFlicker(){
  memset(EEPROM.mem, 0, sizeof(EEPROM.mem)); memset(pwmWrites, 0, sizeof(pwmWrites));
  MobaBus mb; mb.begin();
  MobaBus_Flicker candle(MobaBus_LightOutput(3)); candle.setAddress(910); mb.attachModule(&candle);
  MobaBus_Flicker fire(MobaBus_LightOutput(5), MobaBus_LightOutput(6), FLICKER_FIRE); fire.setAddress(911); mb.attachModule(&fire);
  MobaBus_Flicker steady(MobaBus_LightOutput(33)); steady.setAddress(912); mb.attachModule(&steady);
  run(mb, 1000);
  CHECK(pwmWrites[3] <= 1, "candle stays off until switched on");
  uint8_t on[2] = {1, 1};
  mb.sendPkg(ACCESSORIE, 910, SET, 2, on); mb.sendPkg(ACCESSORIE, 911, SET, 2, on); mb.sendPkg(ACCESSORIE, 912, SET, 2, on);
  int lo = 255, hi = 0; for(int t = 0; t < 400; t++){ run(mb, 10); if(pinPwm[3] < lo) lo = pinPwm[3]; if(pinPwm[3] > hi) hi = pinPwm[3]; }
  CHECK(pwmWrites[3] > 40 && hi - lo > 10 && lo > 20, "candle flickers around a bright level (%d writes, %d..%d)", pwmWrites[3], lo, hi);
  CHECK(pwmWrites[5] > pwmWrites[3] && pwmWrites[6] > 10, "fire is faster, second LED flickers too (%d/%d)", pwmWrites[5], pwmWrites[6]);
  CHECK(pinLevel[33] == HIGH, "output without PWM lights steadily");
  uint8_t off[2] = {0, 1}; mb.sendPkg(ACCESSORIE, 910, SET, 2, off); run(mb, 200);
  CHECK(pinPwm[3] == 0, "candle off");
}

// PWM value of a perceived level, through a probe output on pin 11
static int pwmOf(uint8_t level){ MobaBus_LightOutput probe(11); probe.begin(); probe.setLevel(level); return pinPwm[11]; }

// brightness CVs: the effects stay between min and max
static void testBrightness(){
  memset(EEPROM.mem, 0, sizeof(EEPROM.mem));
  CHECK(MobaBus_scaleLevel(0, 50, 100) == 50 && MobaBus_scaleLevel(255, 50, 100) == 100 && MobaBus_scaleLevel(255, 0, 255) == 255,
        "levels are scaled into min..max");
  int p60 = pwmOf(60), p70 = pwmOf(70), p120 = pwmOf(120), p150 = pwmOf(150);
  MobaBus mb(1500, MOBABUS_NO_PIN, MOBABUS_NO_PIN); mb.begin();
  MobaBus_Flicker fire(MobaBus_LightOutput(3), FLICKER_FIRE); fire.setAddress(930); mb.attachModule(&fire);
  MobaBus_Flicker steady(MobaBus_LightOutput(33)); steady.setAddress(931); mb.attachModule(&steady);
  MobaBus_Blink bulb(MobaBus_LightOutput(46), 1000); bulb.setAddress(932); mb.attachModule(&bulb);
  MobaBus_House h; h.addRoom(MobaBus_LightOutput(5)); h.addRoom(MobaBus_LightOutput(6), ROOM_TV); h.addRoom(MobaBus_LightOutput(36));
  h.setRoomTimes(30, 40, 30, 40); h.setSwitchTimes(1, 1); h.setAddress(933); mb.attachModule(&h);
  CHECK(fire.writeCV(33, 120) == CV_OK && fire.writeCV(35, 70) == CV_OK, "flicker CV33 max, CV35 min");
  CHECK(steady.writeCV(33, 10) == CV_OK, "low brightness on an output without PWM");
  CHECK(bulb.writeCV(35, 150) == CV_OK && bulb.writeCV(36, 60) == CV_OK, "blink CV35 max, CV36 min");
  CHECK(h.writeCV(39, 120) == CV_OK && h.writeCV(40, 60) == CV_OK, "house CV39 max, CV40 min");
  uint8_t on[2] = {1, 1};
  for(uint16_t a = 930; a <= 933; a++) mb.sendPkg(ACCESSORIE, a, SET, 2, on);
  int lo = 9999, hi = 0, blo = 9999, bhi = 0, tlo = 9999, thi = 0;
  run(mb, 100);    //the SET packets are delivered in loop()
  for(int t = 0; t < 1000; t++){
    run(mb, 10);
    lo = std::min(lo, pinPwm[3]); hi = std::max(hi, pinPwm[3]);
    blo = std::min(blo, pinPwm[46]); bhi = std::max(bhi, pinPwm[46]);
    if(pinPwm[6] > 0){ tlo = std::min(tlo, pinPwm[6]); thi = std::max(thi, pinPwm[6]); }
  }
  CHECK(lo >= p70 && hi <= p120 && hi > lo, "fire flickers between min and max (%d..%d, range %d..%d)", lo, hi, p70, p120);
  CHECK(pinLevel[33] == HIGH, "output without PWM still lights");
  CHECK(blo == p60 && bhi == p150, "blink between min and max (%d..%d, want %d..%d)", blo, bhi, p60, p150);
  CHECK(pinPwm[5] == p120 && pinLevel[36] == HIGH, "lit room at max (%d, want %d), room without PWM on", pinPwm[5], p120);
  CHECK(tlo >= p60 && thi <= p120 && thi > tlo, "TV between min and max (%d..%d)", tlo, thi);
  h.writeCV(39, 150); run(mb, 50);
  CHECK(pinPwm[5] == p150, "a lit room takes a new max at once (%d)", pinPwm[5]);
  // the CVs survive a restart
  { MobaBus mb2(1500, MOBABUS_NO_PIN, MOBABUS_NO_PIN); mb2.begin(); MobaBus_Flicker f2(MobaBus_LightOutput(3), FLICKER_FIRE);
    f2.setAddress(930); mb2.attachModule(&f2); uint8_t v = 0; f2.readCV(35, v);
    CHECK(v == 70, "flicker min after a restart (%d)", v); }
}

// inverted inputs and outputs over CVs
static void testInvert(){
  memset(EEPROM.mem, 0, sizeof(EEPROM.mem));
  struct Capture : FakeBus { uint8_t last = 0xEE; int infos = 0;
    bool Send(MobaDevType t, uint16_t, uint8_t, MobaCmd c, uint8_t len, uint8_t *d){ if(t == FEEDBACK && c == INFO && len){ last = d[0]; infos++; } return true; } } bus;
  for(int p = 20; p < 28; p++) pinLevel[p] = HIGH;     //pull-up, all free
  { MobaBus mb(1700, MOBABUS_NO_PIN, MOBABUS_NO_PIN); mb.begin(); mb.attachInterface(&bus);
    MobaBus_Sensor s(20, 21, 22, 23, 24, 25, 26, 27, true); s.setAddress(3); mb.attachModule(&s); run(mb, 200);
    CHECK(bus.last == 0x00, "all inputs free (%02x)", bus.last);
    CHECK(s.writeCV(33, 0x81) == CV_OK, "CV33 inverts inputs 1 and 8");
    run(mb, 200);
    CHECK(bus.last == 0x81, "inverted inputs are reported at once (%02x)", bus.last);
    pinLevel[20] = LOW; pinLevel[21] = LOW; run(mb, 200);
    CHECK(bus.last == 0x82, "input 1 free when pulled low, input 2 occupied (%02x)", bus.last); }
  { MobaBus mb(1700, MOBABUS_NO_PIN, MOBABUS_NO_PIN); mb.begin(); mb.attachInterface(&bus);
    MobaBus_Sensor s(20, 21, 22, 23, 24, 25, 26, 27, true); s.setAddress(3); mb.attachModule(&s); run(mb, 200);
    CHECK(bus.last == 0x82, "inversion survives a restart (%02x)", bus.last); }

  { MobaBus mb(1700, MOBABUS_NO_PIN, MOBABUS_NO_PIN); mb.begin();
    MobaBus_Output o(37, false); o.setAddress(940); mb.attachModule(&o); o.setTurnout(true);
    CHECK(pinLevel[37] == HIGH, "output on");
    CHECK(o.writeCV(33, 1) == CV_OK && pinLevel[37] == LOW, "CV33 = 1 inverts at once");
    CHECK(o.writeCV(33, 2) == CV_INVALID, "CV33 only 0 or 1");
    MobaBus_Output_2pin c(38, 39, false, 200); c.setAddress(941); mb.attachModule(&c);
    CHECK(pinLevel[38] == LOW && pinLevel[39] == LOW, "coils off");
    CHECK(c.writeCV(34, 1) == CV_OK && pinLevel[38] == HIGH && pinLevel[39] == HIGH, "CV34 inverts the coils"); }
  pinLevel[37] = HIGH; pinLevel[38] = LOW;
  { MobaBus mb(1700, MOBABUS_NO_PIN, MOBABUS_NO_PIN); mb.begin();
    MobaBus_Output o(37, false); o.setAddress(940); mb.attachModule(&o);
    MobaBus_Output_2pin c(38, 39, false, 200); c.setAddress(941); mb.attachModule(&c);
    CHECK(pinLevel[37] == LOW && pinLevel[38] == HIGH, "inverted outputs after a restart"); }
}

static void testBlink(){
  memset(EEPROM.mem, 0, sizeof(EEPROM.mem));
  MobaBus mb; mb.begin();
  MobaBus_Blink cross(MobaBus_LightOutput(34), MobaBus_LightOutput(35), 1000); cross.setAddress(920); mb.attachModule(&cross);
  MobaBus_Blink bulb(MobaBus_LightOutput(46), 1000); bulb.setFade(200); bulb.setAddress(921); mb.attachModule(&bulb);
  uint8_t on[2] = {1, 1}; mb.sendPkg(ACCESSORIE, 920, SET, 2, on); mb.sendPkg(ACCESSORIE, 921, SET, 2, on);
  int both = 0, none = 0, changes = 0, last = pinLevel[34]; bool midLevel = false;
  for(int t = 0; t < 400; t++){
    run(mb, 10);
    if(pinLevel[34] && pinLevel[35]) both++;
    if(!pinLevel[34] && !pinLevel[35]) none++;
    if(pinLevel[34] != last){ changes++; last = pinLevel[34]; }
    if(pinPwm[46] > 10 && pinPwm[46] < 240) midLevel = true;
  }
  CHECK(both == 0 && none < 5, "crossing lights alternate (both %d, none %d)", both, none);
  CHECK(changes >= 7 && changes <= 9, "1 Hz: 8 changes in 4 s (%d)", changes);
  CHECK(midLevel, "bulb fades");
  uint8_t off[2] = {0, 1}; mb.sendPkg(ACCESSORIE, 920, SET, 2, off); run(mb, 100);
  CHECK(!pinLevel[34] && !pinLevel[35], "crossing off");
}

static void testLightOutputPCA(){
  MobaBus_PCA9685 pca(0x41, 1000);
  MobaBus_LightOutput a(pca, 3), b(pca, 4, true);
  a.begin(); b.begin();
  CHECK(pca.driver.begins == 1 && pca.driver.freq == 1000 && Wire.clock == 400000, "PCA initialized once, 1 kHz, 400 kHz I2C");
  a.setLevel(255); CHECK(pca.driver.pin[3] == 4095, "full level = 4095");
  a.setLevel(128); CHECK(pca.driver.pin[3] > 900 && pca.driver.pin[3] < 1200, "gamma: half perceived = ~1/4 power (%d)", pca.driver.pin[3]);
  int w = pca.driver.pinWrites; a.setLevel(128);
  CHECK(pca.driver.pinWrites == w, "unchanged level is not written again");
  b.set(true); CHECK(pca.driver.pin[4] == 0, "inverted channel");
}

static void testReaddress(){
  memset(EEPROM.mem, 0, sizeof(EEPROM.mem)); pinLevel[PROG] = HIGH;
  const uint16_t st = 500;
  MobaBus mb(st, PROG, LED); FakeBus bus; mb.begin(); mb.attachInterface(&bus);
  TestModule a(ACCESSORIE, 11), b(FEEDBACK, 12), fixed(ACCESSORIE, 13);
  // a and b have stored addresses (no sketch address), fixed has a sketch address
  int16_t sa = st + 1, sb = st + 1 + 16; uint16_t aa = 30, ab = 31;
  EEPROM.mem[sa] = 11; memcpy(&EEPROM.mem[sa + 1], &aa, 2); EEPROM.mem[sb] = 12; memcpy(&EEPROM.mem[sb + 1], &ab, 2);
  mb.attachModule(&a); mb.attachModule(&b); fixed.setAddress(40); mb.attachModule(&fixed);
  CHECK(a.address() == 30 && b.address() == 31 && !mb.addressing(), "stored addresses loaded");
  run(mb, 1500);
  press(mb, 5200);
  CHECK(mb.addressing() && Serial.out.find("New address for module 0") != std::string::npos, "5 s press offers module 0");
  //module 0: 1 blink + pause = 1600 ms, three periods = 3 blinks = 6 changes
  int w = pinWrites[LED]; run(mb, 4800);
  CHECK(pinWrites[LED] - w == 6, "LED blinks once per period for module 0 (%d changes in 3 periods)", pinWrites[LED] - w);
  press(mb, 300);
  CHECK(Serial.out.find("New address for module 1") != std::string::npos, "short press: next module");
  bus.push(FEEDBACK, 77, SET); run(mb, 50);
  CHECK(b.address() == 77 && !mb.addressing(), "module 1 got address 77");
  uint16_t stored; memcpy(&stored, &EEPROM.mem[sb + 1], 2);
  CHECK(stored == 77, "new address stored");
  // timeout keeps the address, the module with sketch address is never offered
  press(mb, 5200); press(mb, 300); press(mb, 300);
  CHECK(!mb.addressing(), "end of the list: module 2 has a sketch address");
  press(mb, 5200); run(mb, 31000, 100);
  CHECK(!mb.addressing() && a.address() == 30, "timeout keeps the address");
}

static void testUart(){
  Stream line; MobaBus_UART uart(line); uart.begin(); MobaBus_Packet p;
  line.push("#2,700,0,2,2,1"); CHECK(!uart.Receive(p), "half a line: no packet, no waiting");
  line.push(",1\r\n"); CHECK(uart.Receive(p) && p.meta.address == 700 && p.meta.cmd == SET && p.len == 2 && p.data[0] == 1, "line completed in a second call");
  line.push("#2,700,x,2\r\n#2,5,0,2,3,1,1\r\n"); CHECK(!uart.Receive(p), "broken line and wrong length ignored");
  line.push("#3,12,0,3,1,170\n"); CHECK(uart.Receive(p) && p.meta.type == FEEDBACK && p.data[0] == 170, "next valid line");
  uint8_t d[2] = {1, 0}; uart.Send(ACCESSORIE, 5, 0, SET, 2, d);
  CHECK(line.out == "#2,5,0,2,2,1,0\n", "send format [%s]", line.out.c_str());
}

// CAN: the INT pin saves the SPI transfer, all waiting frames are taken
static void testCan(){
  const int INT = 2;
  MobaBus_CAN can(53, CAN_125KBPS, MCP_8MHZ, INT);
  MobaBus mb; mb.begin();
  CHECK(mb.attachInterface(&can) == 0, "CAN attached");
  pinLevel[INT] = HIGH; MobaBus_Packet p;
  for(int i = 0; i < 100; i++) mb.loop(&p);
  CHECK(can._interface.checks == 0, "no SPI polling while INT is high (%d checks)", can._interface.checks);
  for(int i = 0; i < 3; i++){ CanFrame f{can.CanAddrAssemble(FEEDBACK, 5 + i, 0, INFO), 1, {(uint8_t)i}}; can._interface.rx.push_back(f); }
  pinLevel[INT] = LOW;      //the MCP2515 signals waiting frames
  int got = 0; for(int i = 0; i < 5; i++){ if(mb.loop(&p) && p.meta.type == FEEDBACK) got++; if(can._interface.rx.empty()) pinLevel[INT] = HIGH; }
  CHECK(got == 3 && p.meta.address == 7, "all frames received (%d)", got);
  MobaBus_CAN noInt(53, CAN_125KBPS, MCP_8MHZ, 255); MobaBus mb2; mb2.begin(); mb2.attachInterface(&noInt);
  mb2.loop(&p); CHECK(noInt._interface.checks > 0, "without INT pin the controller is polled");
  MobaBus_CAN broken(53, CAN_125KBPS, MCP_8MHZ, 255); broken._interface.initResult = CAN_FAILINIT;
  MobaBus mb3; CHECK(mb3.attachInterface(&broken) == 254, "missing MCP2515 is not attached");
}


// configuration over the bus: send like a command station, collect the CONFIG_INFO answer
struct CvAnswer { bool got = false; uint16_t addr = 0; uint8_t value = 0, status = 255; };
static CvAnswer cv(MobaBus &mb, MobaDevType type, uint16_t addr, MobaCmd cmd, uint16_t cvNum, uint8_t value = 0){
  uint8_t d[3] = {(uint8_t)(cvNum >> 8), (uint8_t)cvNum, value};
  mb.sendPkg(type, addr, cmd, cmd == CONFIG_WRITE ? 3 : 2, d);
  CvAnswer a; MobaBus_Packet p;
  for(int i = 0; i < 20; i++){
    fakeMillis += 1;
    if(mb.loop(&p) && p.meta.cmd == CONFIG_INFO && ((p.data[0] << 8) | p.data[1]) == cvNum){
      a.got = true; a.addr = p.meta.address; a.value = p.data[2]; a.status = p.data[3];
    }
  }
  return a;
}

static void testConfig(){
  memset(EEPROM.mem, 0, sizeof(EEPROM.mem)); pinLevel[PROG] = HIGH;
  {
    MobaBus mb(600, PROG, LED); mb.begin();
    MobaBus_Servo s(32, 70, 110, 200, 100); s.setAddress(720); mb.attachModule(&s);
    MobaBus_Output o(31, false); o.setAddress(710); mb.attachModule(&o);
    run(mb, 100);
    CvAnswer a = cv(mb, ACCESSORIE, 720, CONFIG_READ, 33);
    CHECK(a.got && a.status == CV_OK && a.value == 70 && a.addr == 720, "read servo angle0 (%d %d)", a.status, a.value);
    a = cv(mb, ACCESSORIE, 720, CONFIG_READ, 7);  CHECK(a.value == MOBABUS_VERSION, "CV7 version");
    a = cv(mb, ACCESSORIE, 720, CONFIG_READ, 8);  CHECK(a.value == 13, "CV8 manufacturer DIY");
    a = cv(mb, ACCESSORIE, 720, CONFIG_READ, 30); CHECK(a.value == 3, "CV30 type id servo");
    a = cv(mb, ACCESSORIE, 720, CONFIG_WRITE, 30, 5); CHECK(a.status == CV_READONLY, "CV30 read only");
    a = cv(mb, ACCESSORIE, 720, CONFIG_READ, 99); CHECK(a.status == CV_UNKNOWN, "unknown CV");
    a = cv(mb, ACCESSORIE, 720, CONFIG_WRITE, 33, 200); CHECK(a.status == CV_INVALID, "angle > 180 invalid");
    // the turnout is in position 1: changing angle1 moves the servo at once
    s.setTurnout(true, true); run(mb, 2000);
    a = cv(mb, ACCESSORIE, 720, CONFIG_WRITE, 34, 100);
    CHECK(a.status == CV_OK && a.value == 100, "write angle1");
    run(mb, 2000);
    CHECK(s.servo.writes.back() == 100, "servo moved to the new angle (%d)", s.servo.writes.back());
    // address change: CV1 is kept until CV9, the answer still has the old address
    a = cv(mb, ACCESSORIE, 710, CONFIG_WRITE, 1, 0xE9);
    CHECK(a.status == CV_OK && o.address() == 710, "CV1 alone does not move the module");
    a = cv(mb, ACCESSORIE, 710, CONFIG_WRITE, 9, 3);
    CHECK(a.status == CV_OK && a.addr == 710 && o.address() == 1001, "CV1/CV9 = 1001 (%d)", o.address());
    a = cv(mb, ACCESSORIE, 1001, CONFIG_READ, 1);
    CHECK(a.got && a.value == 0xE9, "module answers at the new address");
  }
  // restart: the CV values and the CV address win over the sketch
  {
    MobaBus mb(600, PROG, LED); mb.begin();
    MobaBus_Servo s(32, 70, 110, 200, 100); s.setAddress(720); mb.attachModule(&s);
    MobaBus_Output o(31, false); o.setAddress(710); mb.attachModule(&o);
    CHECK(s.servo.writes[0] == 100, "servo starts at the CV angle, not the sketch angle (%d)", s.servo.writes[0]);
    CHECK(o.address() == 1001, "CV address wins over the sketch address (%d)", o.address());
    CvAnswer a = cv(mb, ACCESSORIE, 720, CONFIG_WRITE, 8, 8);
    CHECK(a.status == CV_OK, "CV8 = 8");
    a = cv(mb, ACCESSORIE, 720, CONFIG_READ, 34);
    CHECK(a.value == 110, "angle1 back to the sketch value (%d)", a.value);
    cv(mb, ACCESSORIE, 1001, CONFIG_WRITE, 8, 8);
    CHECK(o.address() == 710, "address back to the sketch (%d)", o.address());
    a = cv(mb, ACCESSORIE, 720, CONFIG_WRITE, 8, 3); CHECK(a.status == CV_INVALID, "CV8 only accepts 8");
  }
  {
    MobaBus mb(600, PROG, LED); mb.begin();
    MobaBus_Servo s(32, 70, 110, 200, 100); s.setAddress(720); mb.attachModule(&s);
    MobaBus_Output o(31, false); o.setAddress(710); mb.attachModule(&o);
    CHECK(o.address() == 710 && cv(mb, ACCESSORIE, 720, CONFIG_READ, 34).value == 110, "reset survives the restart");
  }
  // effect modules and a module without EEPROM
  {
    MobaBus mb; mb.begin();
    MobaBus_House h(MobaBus_LightOutput(40)); h.setAddress(900); mb.attachModule(&h);
    MobaBus_Blink b(MobaBus_LightOutput(34), 1000); b.setAddress(920); mb.attachModule(&b);
    MobaBus_Flicker f(MobaBus_LightOutput(3)); f.setAddress(910); mb.attachModule(&f);
    CHECK(cv(mb, ACCESSORIE, 900, CONFIG_READ, 33).value == 12, "house lit min 120 s = 12");
    CHECK(cv(mb, ACCESSORIE, 900, CONFIG_WRITE, 34, 5).status == CV_INVALID, "lit max below lit min is invalid");
    CHECK(cv(mb, ACCESSORIE, 920, CONFIG_WRITE, 33, 50).status == CV_OK && b.period == 500, "blink period 500 ms without EEPROM");
    CHECK(cv(mb, ACCESSORIE, 910, CONFIG_WRITE, 34, 1).status == CV_OK && f.mode == FLICKER_FIRE, "candle becomes fire");
    // discover: every module answers, also one without address
    TestModule loose(FEEDBACK, 15); mb.attachModule(&loose);
    mb.discover();
    int ann = 0; bool zero = false; MobaBus_Packet p;
    for(int i = 0; i < 20; i++){ fakeMillis++; if(mb.loop(&p) && p.meta.cmd == ANNOUNCE){ ann++; if(p.meta.address == 0 && p.data[0] == 15) zero = true; } }
    CHECK(ann == 4 && zero, "4 modules announced, the one without address too (%d)", ann);
  }
}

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

  testNoPins();
  testSketchAddress();
  testLocalDelivery();
  testInterfaceAttach();
  testStateRestore();
  testServoPCA();
  testHouse();
  testFlicker();
  testBlink();
  testBrightness();
  testInvert();
  testLightOutputPCA();
  testReaddress();
  testUart();
  testCan();
  testConfig();

  printf("%s (%d failures)\n", fails ? "FAILED" : "all MobaBus tests passed", fails);
  return fails != 0;
}

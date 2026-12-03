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
#include "MobaBus_MCP23017.h"
#include "MobaBus_House.h"
#include "MobaBus_Flicker.h"
#include "MobaBus_Blink.h"
#include "MobaBus_UART.h"
#include "MobaBus_Light.h"
#include "MobaBus_Universal.h"
#undef private
#undef protected
#include <deque>
#include <vector>
#include <algorithm>
uint32_t fakeMillis = 1000; int pinLevel[100]; int pinWrites[100]; int pinPwm[100]; int pwmWrites[100]; int badPin = 0;
SerialStub Serial; EEPROMClass EEPROM; TwoWire Wire; std::mt19937 rng(42);
int fails = 0;
#define CHECK(c, ...) do{ if(!(c)){ printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } }while(0)
const int PROG = 26, LED = 27;

struct FakeBus : MobaBus_Interface {
  std::deque<MobaBus_Packet> rx; int sent = 0; std::vector<MobaBus_Packet> tx;
  bool begin(){ return true; }
  bool Send(MobaDevType t, uint16_t a, uint8_t port, MobaCmd c, uint8_t len, uint8_t *d){
    sent++; MobaBus_Packet p; p.meta.type = t; p.meta.address = a; p.meta.port = port; p.meta.cmd = c; p.len = len;
    for(int i = 0; i < len; i++) p.data[i] = d[i]; tx.push_back(p); return true; }
  bool Receive(MobaBus_Packet &p){ if(rx.empty()) return false; p = rx.front(); rx.pop_front(); return true; }
  void push(MobaDevType t, uint16_t a, MobaCmd c){ MobaBus_Packet p; p.meta.type = t; p.meta.address = a; p.meta.port = 0; p.meta.cmd = c; rx.push_back(p); }
};
struct TestModule : MobaBus_Module {
  MobaDevType t; uint8_t typeId; int loops = 0;
  TestModule(MobaDevType t, uint8_t id): t(t), typeId(id) {}
  bool begin(){ init(F("Test"), t, typeId, 4); return true; }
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
    CHECK(s.servo->writes[0] == 110 && v == 60, "position and CV survive the restart (%d, CV33 = %d)", s.servo->writes[0], v); }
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
    CHECK(!s.servo->writes.empty() && s.servo->writes[0] == 70, "servo starts at angle0 without saved position (%d)", s.servo->writes.empty() ? -1 : s.servo->writes[0]);
    bool zero = false; run(mb, 500); for(int a: s.servo->writes) if(a == 0) zero = true;
    CHECK(!zero, "servo never runs to 0 degrees");
    s.setTurnout(true, true); s.setTurnout(true, false);    //activate, deactivate right after
    run(mb, 3000);
    CHECK(s.servo->writes.back() == 110, "deactivate does not stop the move (at %d)", s.servo->writes.back());
    CHECK(!s.servo->attached(), "signal off after autoPowerOff"); }
  { MobaBus mb(300, PROG, LED); mb.begin(); MobaBus_Servo s(32, 70, 110, 200, 100); s.setAddress(720); mb.attachModule(&s);
    CHECK(s.servo->writes[0] == 110, "servo starts at the saved position 1 (%d)", s.servo->writes[0]); }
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
  Wire.present[0x41] = true;
  MobaBus_PCA9685 pca(0x41, 1000);
  MobaBus_LightOutput a(pca, 3), b(pca, 4, true);
  a.begin(); b.begin();
  // prescale = round(25 MHz / (4096 * 1000 Hz)) - 1 = 5
  CHECK(Wire.reg[0x41][0xFE] == 5 && Wire.reg[0x41][0] == 0xA0 && Wire.clock == 400000, "1 kHz (prescale %d), running with auto increment, 400 kHz I2C", Wire.reg[0x41][0xFE]);
  a.setLevel(255); CHECK(Wire.duty(0x41, 3) == 4095, "full level = fully on");
  a.setLevel(128); CHECK(Wire.duty(0x41, 3) > 900 && Wire.duty(0x41, 3) < 1200, "gamma: half perceived = ~1/4 power (%d)", Wire.duty(0x41, 3));
  int w = Wire.transmissions; a.setLevel(128);
  CHECK(Wire.transmissions == w, "unchanged level is not written again");
  b.set(true); CHECK(Wire.duty(0x41, 4) == 0, "inverted channel");
  // servo board: 50 Hz, prescale 121, 1500 us = 1500 * 25 / 122 steps
  MobaBus_PCA9685 sv(0x42, 50); sv.setPulseUs(0, 1500);
  CHECK(Wire.reg[0x42][0xFE] == 121 && Wire.off(0x42, 0) == 307, "servo pulse (prescale %d, off %d)", Wire.reg[0x42][0xFE], Wire.off(0x42, 0));
  sv.setPulseUs(0, 0); CHECK(Wire.duty(0x42, 0) == 0, "no signal");
  CHECK(pca.present() && !sv.present(), "board detection");
  sv.setFrequency(1000); sv.setChannel(1, 2000, false);
  CHECK(Wire.reg[0x42][0xFE] == 5, "new frequency after setFrequency()");
}

// MCP23017: registers, outputs over MobaBus_LightOutput, a feedback module on its inputs
static void testMCP23017(){
  memset(EEPROM.mem, 0, sizeof(EEPROM.mem));
  const uint8_t A = 0x21;
  Wire.present[A] = true;
  MobaBus_MCP23017 mcp(A), none(0x27);
  CHECK(mcp.present() && !none.present(), "chip detection");
  mcp.begin();
  CHECK(Wire.reg[A][0x0A] == 0 && Wire.r16(A, 0x00) == 0xFFFF, "IOCON bank 0, all pins inputs after begin");
  mcp.pinMode(3, OUTPUT); mcp.digitalWrite(3, HIGH); mcp.digitalWrite(9, HIGH);
  CHECK(Wire.r16(A, 0x00) == 0xFFF7 && Wire.r16(A, 0x14) == 0x0208, "pin 3 output and HIGH, pin 9 latched (dir %04x, olat %04x)", Wire.r16(A, 0x00), Wire.r16(A, 0x14));
  int w = Wire.transmissions; mcp.digitalWrite(3, HIGH);
  CHECK(Wire.transmissions == w, "unchanged level is not written again");
  mcp.pinMode(12, INPUT_PULLUP); Wire.reg[A][0x13] = 0x10;
  CHECK(Wire.r16(A, 0x0C) == 0x1000 && mcp.digitalRead(12) && !mcp.digitalRead(11), "pull-up and digitalRead on port B");
  mcp.pinMode(12, INPUT); CHECK(Wire.r16(A, 0x0C) == 0, "pull-up off again");

  // outputs: on/off only, a pin becomes an output on its first use
  MobaBus_LightOutput l(mcp, 5), inv(mcp, 6, true);
  l.begin(); inv.begin();
  CHECK(!l.isDimmable() && !(Wire.r16(A, 0x00) & 0x60), "not dimmable, pins 5 and 6 outputs");
  l.setLevel(200); inv.setLevel(0);
  CHECK((Wire.r16(A, 0x14) & 0x60) == 0x60, "level 200 = on, inverted off = HIGH");
  l.setLevel(100); CHECK(!(Wire.r16(A, 0x14) & 0x20), "level 100 = off");
  { MobaBus mb(1800, MOBABUS_NO_PIN, MOBABUS_NO_PIN); mb.begin();
    MobaBus_Output o(MobaBus_LightOutput(mcp, 14)); o.setAddress(950); mb.attachModule(&o);
    uint8_t on[2] = {1, 1}; mb.sendPkg(ACCESSORIE, 950, SET, 2, on); run(mb, 20);
    CHECK(!(Wire.r16(A, 0x00) & 0x4000) && (Wire.r16(A, 0x14) & 0x4000), "MobaBus_Output on pin 14 switched on");
    MobaBus_Blink b(MobaBus_LightOutput(mcp, 13), 1000); b.setAddress(951); mb.attachModule(&b);
    mb.sendPkg(ACCESSORIE, 951, SET, 2, on); int changes = 0; bool last = false;
    for(int i = 0; i < 200; i++){ run(mb, 10); bool now = Wire.r16(A, 0x14) & 0x2000; if(now != last){ changes++; last = now; } }
    CHECK(changes >= 3 && changes <= 5, "blink light on the MCP (%d changes in 2 s)", changes); }

  // inputs: two feedback modules share one read of the chip, pin 0 is a pin here
  struct Capture : FakeBus { uint8_t last[4] = {0xEE, 0xEE, 0xEE, 0xEE};
    bool Send(MobaDevType t, uint16_t a, uint8_t, MobaCmd c, uint8_t len, uint8_t *d){ if(t == FEEDBACK && c == INFO && len && a < 4) last[a] = d[0]; return true; } } bus;
  Wire.reg[A][0x12] = 0xFF; Wire.reg[A][0x13] = 0xFF;      //pull-up, all free
  { MobaBus mb(1800, MOBABUS_NO_PIN, MOBABUS_NO_PIN); mb.begin(); mb.attachInterface(&bus);
    MobaBus_Sensor s1(mcp, 0, 1, 2, 3, 4, MOBABUS_NO_PIN, MOBABUS_NO_PIN, 8, true);
    MobaBus_Sensor s2(mcp, 9, 10, 11, MOBABUS_NO_PIN, MOBABUS_NO_PIN, MOBABUS_NO_PIN, MOBABUS_NO_PIN, MOBABUS_NO_PIN, true);
    s1.setAddress(1); s2.setAddress(2); mb.attachModule(&s1); mb.attachModule(&s2); run(mb, 200);
    CHECK((Wire.r16(A, 0x0C) & 0x0F1F) == 0x0F1F && (Wire.r16(A, 0x00) & 0x0F1F) == 0x0F1F, "sensor pins are inputs with pull-up (dir %04x, pu %04x)", Wire.r16(A, 0x00), Wire.r16(A, 0x0C));
    CHECK(bus.last[1] == 0 && bus.last[2] == 0, "all inputs free (%02x %02x)", bus.last[1], bus.last[2]);
    Wire.reg[A][0x12] = 0xFE; Wire.reg[A][0x13] = 0xFC; run(mb, 200);
    CHECK(bus.last[1] == 0x81 && bus.last[2] == 0x01, "pin 0 and 8 -> sensor 1 inputs 1 and 8, pin 9 -> sensor 2 input 1 (%02x %02x)", bus.last[1], bus.last[2]);
    int r = Wire.reads; run(mb, 1000);
    CHECK(Wire.reads - r <= 100, "one I2C read per loop for both sensors (%d reads in 100 loops)", Wire.reads - r); }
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
    CHECK(s.servo->writes.back() == 100, "servo moved to the new angle (%d)", s.servo->writes.back());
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
    CHECK(s.servo->writes[0] == 100, "servo starts at the CV angle, not the sketch angle (%d)", s.servo->writes[0]);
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
    // the answer comes after a random wait of up to 50 ms
    for(int i = 0; i < 80; i++){ fakeMillis++; if(mb.loop(&p) && p.meta.cmd == ANNOUNCE){ ann++; if(p.meta.address == 0 && p.data[0] == 15) zero = true; } }
    CHECK(ann == 4 && zero, "4 modules announced, the one without address too (%d)", ann);
  }
}


// dimmable light: on/off brightness and fading
static void testLight(){
  memset(EEPROM.mem, 0, sizeof(EEPROM.mem));
  MobaBus mb(0); FakeBus bus; mb.begin(); mb.attachInterface(&bus);
  MobaBus_Light led((MobaBus_LightOutput(9))); led.setAddress(930); mb.attachModule(&led);
  CHECK(pinPwm[9] == 0, "starts off");
  uint8_t on[2] = {1, 1}, off[2] = {0, 1};
  mb.sendPkg(ACCESSORIE, 930, SET, 2, on); run(mb, 20);
  CHECK(pinPwm[9] == 255 && led.isOn(), "on at once without fade");
  led.writeCV(35, 50); led.writeCV(34, 40);        // 500 ms fade, glows with 40 while off
  mb.sendPkg(ACCESSORIE, 930, SET, 2, off); run(mb, 250);
  CHECK(pinPwm[9] > 20 && pinPwm[9] < 200, "half way after 250 ms (%d)", pinPwm[9]);
  run(mb, 400);
  int glow = (40 * 40) / 255;
  CHECK(pinPwm[9] == glow, "off brightness reached (%d, want %d)", pinPwm[9], glow);
  led.writeCV(33, 128); mb.sendPkg(ACCESSORIE, 930, SET, 2, on); run(mb, 700);
  CHECK(pinPwm[9] == (128 * 128) / 255, "on brightness 128 (%d)", pinPwm[9]);
  MobaBus_Light plain((MobaBus_LightOutput(4))); plain.setAddress(931); mb.attachModule(&plain);
  plain.writeCV(35, 50); mb.sendPkg(ACCESSORIE, 931, SET, 2, on); run(mb, 20);
  CHECK(pinLevel[4] == 1, "pin without PWM switches at once");
}

// universal board: configuration over BOARD_WRITE, modules built from it
static FakeBus *uniBus; static MobaBus *uniMb;
static MobaBus_Packet *boardCmd(MobaCmd cmd, uint16_t board, uint16_t reg, std::vector<uint8_t> v){
  MobaBus_Packet p; p.meta.type = ALL; p.meta.address = 0; p.meta.port = 0; p.meta.cmd = cmd;
  p.data[0] = board >> 8; p.data[1] = board; p.data[2] = reg >> 8; p.data[3] = reg; p.len = 4;
  for(uint8_t x: v) p.data[p.len++] = x;
  uniBus->tx.clear(); uniBus->rx.push_back(p);
  // one packet per loop(): after a new configuration the local packets of the modules come first
  for(int i = 0; i < 60; i++){
    run(*uniMb, 10);
    for(auto &t: uniBus->tx) if(t.meta.cmd == BOARD_INFO && t.data[2] == p.data[2] && t.data[3] == p.data[3]){ static MobaBus_Packet r; r = t; return &r; }
  }
  return NULL;
}
static uint8_t uniWrite(uint16_t reg, std::vector<uint8_t> v){
  MobaBus_Packet *r = boardCmd(BOARD_WRITE, uniMb->getBoardID(), reg, v); return r ? r->data[4] : 99; }
static void uniSlot(uint8_t s, uint8_t f, std::vector<uint8_t> io, uint16_t addr, uint8_t p1 = 0, uint8_t p2 = 0){
  uint16_t r = 16 + s * 13; uniWrite(r, {f});
  std::vector<uint8_t> ios(8, 255); for(size_t i = 0; i < io.size(); i++) ios[i] = io[i];
  uniWrite(r + 1, {ios[0], ios[1], ios[2], ios[3]}); uniWrite(r + 5, {ios[4], ios[5], ios[6], ios[7]});
  uniWrite(r + 9, {p1, p2, (uint8_t)addr, (uint8_t)(addr >> 8)});
}
//after the answer the INFO and ANNOUNCE packets of the new modules are still in the queue
static MobaBus_Packet *uniTake(){ MobaBus_Packet *r = boardCmd(BOARD_WRITE, uniMb->getBoardID(), 0, {1}); static MobaBus_Packet c; if(r) c = *r; run(*uniMb, 200); return r ? &c : NULL; }

static void testUniversal(){
  CHECK(MOBABUS_EEPROM_SIZE + 2 + UNI_SLOTS * UNI_SLOT_REGS <= 1024, "configuration fits into the EEPROM of a Nano");
  memset(EEPROM.mem, 0xFF, sizeof(EEPROM.mem)); memset(Wire.present, 0, sizeof(Wire.present));
  for(int p = 0; p < 30; p++){ pinLevel[p] = HIGH; pinPwm[p] = 0; }
  MobaBus mb(0); FakeBus bus; uniBus = &bus; uniMb = &mb;
  mb.begin(); mb.attachInterface(&bus);
  MobaBus_Universal uni(mb); uni.begin();
  uint16_t id = mb.getBoardID();
  CHECK(id != 0 && id != 0xFFFF, "board id made");
  CHECK(mb.usedSlots() == 0, "empty configuration");

  // discover: the board answers although it has no module
  bus.tx.clear(); bus.push(ALL, 0, DISCOVER); run(mb, 100);
  bool ann = false; for(auto &t: bus.tx) if(t.meta.cmd == BOARD_ANNOUNCE && t.data[0] == (id >> 8) && t.data[1] == (id & 0xFF) && t.data[5] == 16) ann = true;
  CHECK(ann, "BOARD_ANNOUNCE on DISCOVER");

  // reading: abilities, slot bytes, unknown register, other board
  MobaBus_Packet *r = boardCmd(BOARD_READ, id, UNI_REG_CAPS + 3, {3});
  CHECK(r && r->data[4] == BOARD_OK && r->len == 8, "read 3 registers");
  CHECK(r && r->data[5] == (UNI_CAP_IN | UNI_CAP_OUT | UNI_CAP_SERVO | UNI_CAP_PWM) && r->data[6] == (UNI_CAP_IN | UNI_CAP_OUT | UNI_CAP_SERVO),
        "D3 has PWM, D4 not");
  r = boardCmd(BOARD_READ, id, UNI_REG_CAPS + 10, {1}); CHECK(r && r->data[5] == 0, "CS pin of the CAN module is not offered");
  r = boardCmd(BOARD_READ, id, UNI_REG_CAPS + 20, {1}); CHECK(r && r->data[5] == (UNI_CAP_IN | UNI_CAP_ANALOG), "A6 input only");
  r = boardCmd(BOARD_READ, id, 4, {2}); CHECK(r && r->data[5] == 16 && r->data[6] == 2, "16 slots, configuration version 2");
  r = boardCmd(BOARD_READ, id, 256 + 3, {1}); CHECK(r && r->data[4] == BOARD_UNKNOWN, "abilities no longer at 256 (version 1)");
  r = boardCmd(BOARD_READ, id, 16, {2}); CHECK(r && r->data[5] == 0 && r->data[6] == 255, "empty slot: no function, no IO");
  r = boardCmd(BOARD_READ, id, 600, {1}); CHECK(r && r->data[4] == BOARD_UNKNOWN, "unknown register");
  CHECK(uniWrite(4, {3}) == BOARD_READONLY && uniWrite(16, {UNI_FUNCTIONS}) == BOARD_INVALID, "read only and invalid writes");
  CHECK(boardCmd(BOARD_READ, id ^ 1, 0, {1}) == NULL, "another board id is not answered");

  // the Berg: 2 sensors, LED, 2 candles on Nano pins
  uniSlot(0, UNI_SENSOR, {3, 4}, 2);
  uniSlot(1, UNI_LED, {9}, 1011);
  uniSlot(2, UNI_CANDLE, {5}, 1015);
  uniSlot(3, UNI_CANDLE, {6}, 1016);
  r = uniTake();
  CHECK(r && r->data[4] == BOARD_OK && r->data[5] == BOARD_OK && r->data[6] == 255, "configuration taken (status %d)", r ? r->data[4] : -1);
  CHECK(mb.usedSlots() == 4, "4 modules built");
  CHECK(mb.module(0)->getModuleTypeID() == 100 && mb.module(0)->address() == 2, "sensor = feedback module 2");
  CHECK(mb.module(1)->getModuleTypeID() == 8 && mb.module(1)->address() == 1011, "LED at 1011");
  CHECK(mb.module(2)->getModuleTypeID() == 6 && mb.module(3)->address() == 1016, "candles");
  int announces = 0; for(auto &t: bus.tx) if(t.meta.cmd == ANNOUNCE && t.len == 7 && (t.data[6] & MOBABUS_ANNOUNCE_CONFIGURABLE) && t.data[4] == (id >> 8)) announces++;
  CHECK(announces == 4, "new modules announce themselves with board id and flag (%d)", announces);

  uint8_t on[2] = {1, 1};
  mb.sendPkg(ACCESSORIE, 1011, SET, 2, on); mb.sendPkg(ACCESSORIE, 1015, SET, 2, on); run(mb, 300);
  CHECK(pinPwm[9] == 255, "LED on");
  CHECK(pinPwm[5] > 0, "candle flickers");
  bus.tx.clear(); pinLevel[3] = LOW; run(mb, 200);
  bool fb = false; for(auto &t: bus.tx) if(t.meta.type == FEEDBACK && t.meta.cmd == INFO && t.meta.address == 2 && (t.data[0] & 1)) fb = true;
  CHECK(fb, "input D3 reported on feedback module 2");
  pinLevel[3] = HIGH;
  mb.module(1)->writeCV(33, 100);

  // errors: the other slots are built anyway
  uniSlot(4, UNI_CANDLE, {4}, 1017);
  r = uniTake(); CHECK(r && r->data[4] == BOARD_IO_UNSUITED && r->data[6] == 4 && mb.usedSlots() == 4, "candle without PWM refused, slot 4");
  uniSlot(4, UNI_LED, {5}, 1017);
  r = uniTake();
 CHECK(r && r->data[4] == BOARD_IO_TWICE, "IO used twice (status %d slot %d)", r ? r->data[4] : -1, r ? r->data[6] : -1);
  uniSlot(4, UNI_ALTERNATE, {7}, 1017);
  r = uniTake(); CHECK(r && r->data[4] == BOARD_IO_COUNT, "alternating flasher needs 2 IOs (status %d slot %d)", r ? r->data[4] : -1, r ? r->data[6] : -1);
  uniSlot(4, UNI_SERVO, {7}, 1018);
  r = uniTake(); CHECK(r && r->data[4] == BOARD_TIMER && r->data[6] == 1, "servo on a pin: no PWM on pin 9 (slot %d)", r ? r->data[6] : -1);
  CHECK(pinPwm[5] == 0 || mb.module(2) != NULL, "rebuilt after the error");

  // PCA9685 for lights, then for servos
  Wire.present[0x40] = true;
  uniSlot(4, UNI_LED, {UNI_PCA_IO + 2}, 1017);
  r = uniTake(); CHECK(r && r->data[4] == BOARD_OK && uni.capabilities(UNI_PCA_IO) == (UNI_CAP_OUT | UNI_CAP_PWM), "LED on the PCA9685");
  mb.sendPkg(ACCESSORIE, 1017, SET, 2, on); run(mb, 20);
  CHECK(Wire.duty(0x40, 2) == 4095 && Wire.reg[0x40][0xFE] == 5, "PCA channel on, 1 kHz (duty %d, prescale %d)", Wire.duty(0x40, 2), Wire.reg[0x40][0xFE]);
  CHECK(uniWrite(1, {1}) == BOARD_OK, "PCA 0x40 for servos");
  r = uniTake(); CHECK(r && r->data[4] == BOARD_IO_UNSUITED && uni.capabilities(UNI_PCA_IO) == UNI_CAP_SERVO, "no LED on a servo board");
  uniSlot(4, UNI_SERVO, {UNI_PCA_IO + 3}, 1018);
  r = uniTake(); CHECK(r && r->data[4] == BOARD_OK && Wire.reg[0x40][0xFE] == 121, "servo on the PCA, 50 Hz");
  run(mb, 100);
  CHECK(Wire.off(0x40, 3) > 100 && Wire.off(0x40, 3) < 500, "servo pulse (%d)", Wire.off(0x40, 3));

  // module pool
  for(int s = 5; s < 16; s++) uniSlot(s, UNI_HOUSE, {}, 0);
  for(int s = 5; s < 9; s++){ uint8_t io = 14 + (s - 5); uniSlot(s, UNI_HOUSE, {io}, 1100 + s); }
  r = uniTake(); CHECK(r && r->data[4] == BOARD_POOL_FULL, "houses do not fit (status %d)", r ? r->data[4] : -1);
  for(int s = 5; s < 16; s++) uniSlot(s, UNI_NONE, {}, 0);
  r = uniTake(); CHECK(r && r->data[4] == BOARD_OK, "fits again");

  // a servo on a pin keeps working through many configurations: the module gives its Servo object
  // back (the library never frees one, after 12 there was none left)
  uniSlot(5, UNI_SERVO, {14}, 1019);
  for(int i = 0; i < 20; i++) uniTake();
  MobaBus_Servo *sv = (MobaBus_Servo *)mb.module(5);
  CHECK(sv && sv->servo && sv->servo->attached() && sv->servo->pin == 14, "servo on a pin after 20 configurations");
  uniSlot(5, UNI_NONE, {}, 0); uniTake();

  // restart: configuration, addresses and CVs survive
  uint8_t cv = 0; mb.module(1)->readCV(33, cv);
  { MobaBus mb2(0); FakeBus bus2; mb2.begin(); mb2.attachInterface(&bus2);
    MobaBus_Universal u2(mb2); u2.begin();
    uint8_t v = 0; if(mb2.module(1)) mb2.module(1)->readCV(33, v);
    CHECK(mb2.getBoardID() == id && mb2.usedSlots() == 5 && mb2.module(1) && mb2.module(1)->address() == 1011 && v == 100 && cv == 100,
          "after a restart (slots %d, CV33 %d)", mb2.usedSlots(), v); }
  uniBus = &bus; uniMb = &mb;
  // another function in slot 1: the CVs of the LED are dropped
  uniSlot(1, UNI_DIGITAL, {9}, 1011);
  r = uniTake(); uint8_t inv = 9; mb.module(1)->readCV(33, inv);
  CHECK(r && r->data[4] == BOARD_OK && mb.module(1)->getModuleTypeID() == 1 && inv == 0, "new function starts with its defaults");
  // without address the module waits and an old address does not come back
  uniSlot(1, UNI_DIGITAL, {9}, 0); uniTake();
  CHECK(!mb.module(1)->initialized(), "slot without address waits");
}

// universal board with a MCP23017 at 0x20
static void testUniversalMCP(){
  memset(EEPROM.mem, 0xFF, sizeof(EEPROM.mem)); memset(Wire.present, 0, sizeof(Wire.present));
  MobaBus mb(0); FakeBus bus; uniBus = &bus; uniMb = &mb;
  mb.begin(); mb.attachInterface(&bus);
  Wire.present[0x20] = true; Wire.reg[0x20][0x12] = 0xFF; Wire.reg[0x20][0x13] = 0xFF;
  MobaBus_Universal uni(mb); uni.begin();
  uint16_t id = mb.getBoardID(); MobaBus_Packet *r; uint8_t on[2] = {1, 1};
  // MCP23017 at 0x20: digital output, sensor and house on its pins, no PWM
  uniSlot(5, UNI_DIGITAL, {UNI_MCP_IO + 9}, 1030);
  uniSlot(6, UNI_SENSOR, {UNI_MCP_IO + 0, UNI_MCP_IO + 1, UNI_MCP_IO + 8}, 5);
  uniSlot(7, UNI_HOUSE, {UNI_MCP_IO + 10, UNI_MCP_IO + 15}, 1031);
  r = uniTake(); CHECK(r && r->data[4] == BOARD_OK && mb.usedSlots() == 3, "modules on the MCP23017 (status %d slot %d)", r ? r->data[4] : -1, r ? r->data[6] : -1);
  r = boardCmd(BOARD_READ, id, 3, {1}); CHECK(r && r->data[5] == 0x04, "register 3: MCP 0x20 found (%02x)", r ? r->data[5] : -1);
  CHECK(uni.capabilities(UNI_MCP_IO) == (UNI_CAP_IN | UNI_CAP_OUT) && uni.capabilities(UNI_MCP_IO + 7) == UNI_CAP_OUT &&
        uni.capabilities(UNI_MCP_IO + 15) == UNI_CAP_OUT && uni.capabilities(UNI_MCP_IO + 16) == 0, "MCP pins: digital, GPA7/GPB7 outputs only, 0x21 missing");
  mb.sendPkg(ACCESSORIE, 1030, SET, 2, on); run(mb, 20);
  CHECK(!(Wire.r16(0x20, 0x00) & 0x0200) && (Wire.r16(0x20, 0x14) & 0x0200), "digital output on GPB1 on");
  CHECK((Wire.r16(0x20, 0x0C) & 0x0103) == 0x0103, "sensor pins with pull-up");
  bus.tx.clear(); Wire.reg[0x20][0x13] = 0xFE; run(mb, 200);
  bool fb = false; for(auto &t: bus.tx) if(t.meta.type == FEEDBACK && t.meta.cmd == INFO && t.meta.address == 5 && t.data[0] == 0x04) fb = true;
  CHECK(fb, "GPB0 = input 3 of feedback module 5");
  Wire.reg[0x20][0x13] = 0xFF;
  uniSlot(8, UNI_LED, {UNI_MCP_IO + 11}, 1032);
  r = uniTake(); CHECK(r && r->data[4] == BOARD_IO_UNSUITED && r->data[6] == 8, "no dimmed LED on the MCP");
  uniSlot(8, UNI_SENSOR, {UNI_MCP_IO + 7}, 6);
  r = uniTake(); CHECK(r && r->data[4] == BOARD_IO_UNSUITED, "GPA7 is no input");
  uniSlot(8, UNI_SENSOR, {7, UNI_MCP_IO + 2}, 6);
  r = uniTake(); CHECK(r && r->data[4] == BOARD_IO_UNSUITED, "a sensor on Nano and MCP pins at once is refused");
  uniSlot(8, UNI_DIGITAL, {UNI_MCP_IO + 9}, 1032);
  r = uniTake(); CHECK(r && r->data[4] == BOARD_IO_TWICE, "MCP pin used twice");
  for(int s = 5; s < 9; s++) uniSlot(s, UNI_NONE, {}, 0);
  r = uniTake(); CHECK(r && r->data[4] == BOARD_OK && Wire.r16(0x20, 0x00) == 0xFFFF && Wire.r16(0x20, 0x0C) == 0 && Wire.r16(0x20, 0x14) == 0,
    "MCP back to inputs without pull-up after the modules are gone");

}

// two boards with the same board id: both see the other one and take new ids
struct LinkBus : MobaBus_Interface {
  std::deque<MobaBus_Packet> rx; LinkBus *peer = NULL; std::vector<MobaBus_Packet> tx;
  bool begin(){ return true; }
  bool Send(MobaDevType t, uint16_t a, uint8_t port, MobaCmd c, uint8_t len, uint8_t *d){
    MobaBus_Packet p; p.meta.type = t; p.meta.address = a; p.meta.port = port; p.meta.cmd = c; p.len = len;
    for(int i = 0; i < len; i++) p.data[i] = d[i];
    tx.push_back(p); if(peer) peer->rx.push_back(p); return true; }
  bool Receive(MobaBus_Packet &p){ if(rx.empty()) return false; p = rx.front(); rx.pop_front(); return true; }
};
static void testBoardCollision(){
  memset(EEPROM.mem, 0xFF, sizeof(EEPROM.mem));
  const uint16_t a = 0, b = 2000;
  uint16_t same = 0x1234;
  memcpy(&EEPROM.mem[a + MOBABUS_EEPROM_SIZE - 2], &same, 2); memcpy(&EEPROM.mem[b + MOBABUS_EEPROM_SIZE - 2], &same, 2);
  MobaBus ma(a), mb(b); LinkBus la, lb; la.peer = &lb; lb.peer = &la;
  ma.begin(); mb.begin(); ma.attachInterface(&la); mb.attachInterface(&lb);
  MobaBus_Universal ua(ma), ub(mb); ua.begin(); ub.begin();
  MobaBus_Light led((MobaBus_LightOutput(3))); led.setAddress(950); mb.attachModule(&led);
  CHECK(ma.getBoardID() == 0x1234 && mb.getBoardID() == 0x1234, "both boards start with the same id");
  // the station asks: DISCOVER reaches both boards
  MobaBus_Packet d; d.meta.type = ALL; d.meta.address = 0; d.meta.port = 0; d.meta.cmd = DISCOVER; d.len = 0;
  la.rx.push_back(d); lb.rx.push_back(d); la.tx.clear(); lb.tx.clear();
  for(int i = 0; i < 30; i++){ fakeMillis += 5; ma.loop(); mb.loop(); }
  uint16_t ia = ma.getBoardID(), ib = mb.getBoardID();
  CHECK(ia != ib, "ids differ after the collision (%04X %04X)", ia, ib);
  uint16_t sa, sb; memcpy(&sa, &EEPROM.mem[a + MOBABUS_EEPROM_SIZE - 2], 2); memcpy(&sb, &EEPROM.mem[b + MOBABUS_EEPROM_SIZE - 2], 2);
  CHECK(sa == ia && sb == ib, "new ids stored");
  bool flagged = false, modFlag = false;
  for(auto &t: la.tx) if(t.meta.cmd == BOARD_ANNOUNCE && t.len == 8 && (t.data[7] & MOBABUS_BOARD_NEW_ID) && t.data[0] == (ia >> 8)) flagged = true;
  for(auto &t: lb.tx) if(t.meta.cmd == ANNOUNCE && (t.data[6] & MOBABUS_ANNOUNCE_NEW_ID) && t.data[4] == (ib >> 8) && t.data[5] == (ib & 0xFF)) modFlag = true;
  CHECK(flagged && modFlag, "announced again with the new id and the flag");
  // the next answers carry no flag and do not change the ids any more
  la.tx.clear(); la.rx.push_back(d); lb.rx.push_back(d);
  for(int i = 0; i < 30; i++){ fakeMillis += 5; ma.loop(); mb.loop(); }
  bool again = false; for(auto &t: la.tx) if(t.meta.cmd == BOARD_ANNOUNCE && (t.data[7] & MOBABUS_BOARD_NEW_ID)) again = true;
  CHECK(ma.getBoardID() == ia && mb.getBoardID() == ib && !again, "stable afterwards");
  // different ids are not touched by the packets of the other board
  CHECK(ma.makeBoardID(0) != 0 && ma.makeBoardID(0x4321) != 0x4321, "new id differs from the old one");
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
  testMCP23017();
  testReaddress();
  testUart();
  testCan();
  testConfig();
  testLight();
  testUniversal();
  testUniversalMCP();
  testBoardCollision();

  printf("%s (%d failures)\n", fails ? "FAILED" : "all MobaBus tests passed", fails);
  return fails != 0;
}

#pragma once
#include <stdint.h>
#include <deque>
//simulated MCP2515: sent frames are recorded, rx holds frames to receive
#define MCP_ANY 0
#define MCP_NORMAL 0
#define CAN_OK 0
#define CAN_FAILINIT 1
#define CAN_MSGAVAIL 3
#define CAN_NOMSG 4
#define CAN_125KBPS 13
#define CAN_250KBPS 15
#define MCP_8MHZ 1
struct CanFrame { uint32_t id; uint8_t len; uint8_t data[8]; };
class MCP_CAN { public:
  uint8_t initResult = CAN_OK; int checks = 0; std::deque<CanFrame> rx, tx;
  MCP_CAN(int){}
  uint8_t begin(uint8_t, uint8_t, uint8_t){ return initResult; }
  uint8_t setMode(uint8_t){ return CAN_OK; }
  uint8_t sendMsgBuf(uint32_t id, uint8_t, uint8_t len, uint8_t *d){ CanFrame f{id, len, {0}}; for(int i = 0; i < len; i++) f.data[i] = d[i]; tx.push_back(f); return CAN_OK; }
  uint8_t checkReceive(){ checks++; return rx.empty() ? CAN_NOMSG : CAN_MSGAVAIL; }
  uint8_t readMsgBuf(uint32_t *id, uint8_t *len, uint8_t *buf){ CanFrame f = rx.front(); rx.pop_front(); *id = f.id; *len = f.len; for(int i = 0; i < f.len; i++) buf[i] = f.data[i]; return CAN_OK; }
};

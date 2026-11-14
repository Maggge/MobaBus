/**
  MobaBus Can Interface

  © 2021, Markus Mair. All rights reserved.

  This file is part of the MobaBus Project

  This program is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include "MobaBus_UART.h"

MobaBus_UART::MobaBus_UART(Stream &serial){
    this->_interface = &serial;
}
    
bool MobaBus_UART::begin(){
    //Clear the serial buffer
    while (_interface->available())
    {
        _interface->read();
    }
    return true;
}

bool MobaBus_UART::Send(MobaDevType type, uint16_t target, uint8_t port, MobaCmd cmd,  uint8_t len, uint8_t *data){
    _interface->print('#');
    _interface->print(type);
    _interface->print(',');
    _interface->print(target);
    _interface->print(',');
    _interface->print(port);
    _interface->print(',');
    _interface->print(cmd);
    _interface->print(',');
    _interface->print(len);
    for(int i = 0; i < len; i++){
        _interface->print(',');
        _interface->print(data[i]);
    }
    _interface->println();
    return true;
}

bool MobaBus_UART::Receive(MobaBus_Packet &pkg){
    //parseInt()/readStringUntil() waited up to a second for missing characters,
    //now the line is collected over several calls
    while(_interface->available()){
        int c = _interface->read();
        if(c == '#'){
            inLine = true;
            lineValid = true;
            field = 0;
            digit = false;
            values[0] = 0;
            continue;
        }
        if(!inLine) continue;               //rest of a broken line
        if(c >= '0' && c <= '9'){
            uint16_t v = values[field] * 10 + (c - '0');
            if(v < values[field]) lineValid = false;     //overflow
            values[field] = v;
            digit = true;
        }
        else if(c == ','){
            if(!digit || field + 1 >= MOBABUS_UART_FIELDS){
                lineValid = false;
            }
            else{
                field++;
                values[field] = 0;
                digit = false;
            }
        }
        else if(c == '\n' || c == '\r'){
            inLine = false;
            if(!lineValid || !digit || field < 4) continue;
            uint8_t len = values[4];
            if(len > 8 || field != 4 + len) continue;     //data does not match the length
            pkg.meta.type = (MobaDevType)values[0];
            pkg.meta.address = values[1];
            pkg.meta.port = values[2];
            pkg.meta.cmd = (MobaCmd)values[3];
            pkg.len = len;
            for(uint8_t i = 0; i < len; i++){
                pkg.data[i] = values[5 + i];
            }
            return true;
        }
        else{
            lineValid = false;              //unexpected character, wait for the next '#'
        }
    }
    return false;
}

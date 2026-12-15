#include "smbus_backend.h"
#include <thread>
#include <chrono>

TridentZ5Device::TridentZ5Device(SMBusBackend* bus) : backend(bus) {}

static bool is_ene_device_addr(u8 addr) {
    return addr >= 0x70 && addr <= 0x77;
}

s32 TridentZ5Device::ene_register_read(u8 addr, ene_register reg) {
    if (!is_ene_device_addr(addr)) {
        return -1;
    }
    
    u16 reg_swapped = ((reg << 8) & 0xFF00) | ((reg >> 8) & 0x00FF);
    
    if (backend->write_word_data(addr, 0x00, reg_swapped) < 0) {
        return -1;
    }
    
    return backend->read_byte_data(addr, 0x81);
}

bool TridentZ5Device::ene_register_write(u8 addr, ene_register reg, u8 val) {
    if (!is_ene_device_addr(addr)) {
        return false;
    }
    
    u16 reg_swapped = ((reg << 8) & 0xFF00) | ((reg >> 8) & 0x00FF);
    
    if (backend->write_word_data(addr, 0x00, reg_swapped) < 0) {
        return false;
    }
    
    if (backend->write_byte_data(addr, 0x01, val) < 0) {
        return false;
    }
    
    return true;
}

bool TridentZ5Device::probe_dimms() {
    detected_addrs.clear();
    
    const u8 candidate_addrs[] = {0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77};
    
    for (u8 addr : candidate_addrs) {
        s32 result = backend->read_byte(addr);
        if (result >= 0) {
            s32 mode = ene_register_read(addr, ENE_REG_MODE);
            if (mode >= 0 && mode != 0xFF) {
                detected_addrs.push_back(addr);
            }
        }
    }
    
    return !detected_addrs.empty();
}

std::vector<u8> TridentZ5Device::scan_addresses(u8 first, u8 last) {
    std::vector<u8> found;
    for (u16 value = first; value <= last; value++) {
        s32 result = backend->read_byte((u8)value);
        if (result >= 0) {
            found.push_back((u8)value);
        }
    }
    return found;
}

std::vector<u8> TridentZ5Device::get_detected_dimms() const {
    return detected_addrs;
}

s32 TridentZ5Device::read_mode(u8 addr) {
    return ene_register_read(addr, ENE_REG_MODE);
}

bool TridentZ5Device::write_mode(u8 addr, u8 mode) {
    s32 old_mode = read_mode(addr);
    if (old_mode < 0) {
        return false;
    }
    
    if (!ene_register_write(addr, ENE_REG_MODE, mode)) {
        return false;
    }
    
    if (!ene_register_write(addr, ENE_REG_APPLY, ENE_APPLY_VAL)) {
        return false;
    }
    
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    
    s32 verify = read_mode(addr);
    return (verify == mode);
}

bool TridentZ5Device::apply_mode(u8 addr) {
    return ene_register_write(addr, ENE_REG_APPLY, ENE_APPLY_VAL);
}

bool TridentZ5Device::save_mode(u8 addr) {
    return ene_register_write(addr, ENE_REG_APPLY, ENE_SAVE_VAL);
}

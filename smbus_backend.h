#pragma once

#include <cstdint>
#include <string>
#include <vector>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int32_t s32;

typedef uint16_t ene_register;
typedef uint8_t ene_dev_id;

#define ENE_APPLY_VAL 0x01
#define ENE_SAVE_VAL 0xAA

enum {
    ENE_REG_MODE = 0x8021,
    ENE_REG_APPLY = 0x80A0,
};

class SMBusBackend {
public:
    virtual ~SMBusBackend() = default;
    
    virtual bool initialize() = 0;
    virtual void shutdown() = 0;
    
    virtual s32 read_byte(u8 addr) = 0;
    virtual s32 read_byte_data(u8 addr, u8 command) = 0;
    virtual s32 write_byte_data(u8 addr, u8 command, u8 value) = 0;
    virtual s32 write_word_data(u8 addr, u8 command, u16 value) = 0;
    virtual void dump_diagnostics() {}
    
    virtual std::string get_device_name() const = 0;
    virtual u16 get_pci_vendor() const = 0;
    virtual u16 get_pci_device() const = 0;
};

class TridentZ5Device {
private:
    SMBusBackend* backend;
    std::vector<u8> detected_addrs;
    
public:
    explicit TridentZ5Device(SMBusBackend* bus);
    
    bool probe_dimms();
    std::vector<u8> scan_addresses(u8 first, u8 last);
    std::vector<u8> get_detected_dimms() const;
    
    s32 read_mode(u8 addr);
    bool write_mode(u8 addr, u8 mode);
    bool apply_mode(u8 addr);
    bool save_mode(u8 addr);
    
    s32 ene_register_read(u8 addr, ene_register reg);
    bool ene_register_write(u8 addr, ene_register reg, u8 val);
};

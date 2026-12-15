#pragma once

#include "smbus_backend.h"

#ifdef __linux__

#include <string>

class LinuxI2cDevBackend : public SMBusBackend {
private:
    int fd;
    std::string device_path;
    u16 pci_vendor;
    u16 pci_device;
    
public:
    LinuxI2cDevBackend(const std::string& i2c_device, u16 vendor, u16 device);
    ~LinuxI2cDevBackend() override;
    
    bool initialize() override;
    void shutdown() override;
    
    s32 read_byte(u8 addr) override;
    s32 read_byte_data(u8 addr, u8 command) override;
    s32 write_byte_data(u8 addr, u8 command, u8 value) override;
    s32 write_word_data(u8 addr, u8 command, u16 value) override;
    
    std::string get_device_name() const override;
    u16 get_pci_vendor() const override;
    u16 get_pci_device() const override;
};

std::vector<LinuxI2cDevBackend*> enumerate_linux_i2c_hosts();

#endif

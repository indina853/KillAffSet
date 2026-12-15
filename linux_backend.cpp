#ifdef __linux__

#include "linux_backend.h"
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <cstring>
#include <cstdlib>

#define I2C_SMBUS_READ 1
#define I2C_SMBUS_WRITE 0
#define I2C_SMBUS_BYTE 1
#define I2C_SMBUS_BYTE_DATA 2
#define I2C_SMBUS_WORD_DATA 3

union i2c_smbus_data {
    u8 byte;
    u16 word;
    u8 block[34];
};

struct i2c_smbus_ioctl_data {
    char read_write;
    u8 command;
    int size;
    union i2c_smbus_data* data;
};

LinuxI2cDevBackend::LinuxI2cDevBackend(const std::string& i2c_device, u16 vendor, u16 device)
    : fd(-1), device_path(i2c_device), pci_vendor(vendor), pci_device(device) {}

LinuxI2cDevBackend::~LinuxI2cDevBackend() {
    shutdown();
}

bool LinuxI2cDevBackend::initialize() {
    fd = open(device_path.c_str(), O_RDWR);
    return fd >= 0;
}

void LinuxI2cDevBackend::shutdown() {
    if (fd >= 0) {
        close(fd);
        fd = -1;
    }
}

static s32 i2c_smbus_xfer(int handle, u8 addr, char read_write, u8 command, int size, union i2c_smbus_data* data) {
    struct i2c_smbus_ioctl_data args;
    
    ioctl(handle, I2C_SLAVE, addr);
    
    args.read_write = read_write;
    args.command = command;
    args.size = size;
    args.data = data;
    
    return ioctl(handle, I2C_SMBUS, &args);
}

s32 LinuxI2cDevBackend::read_byte(u8 addr) {
    i2c_smbus_data data;
    if (i2c_smbus_xfer(fd, addr, I2C_SMBUS_READ, 0, I2C_SMBUS_BYTE, &data)) {
        return -1;
    }
    return data.byte;
}

s32 LinuxI2cDevBackend::read_byte_data(u8 addr, u8 command) {
    i2c_smbus_data data;
    if (i2c_smbus_xfer(fd, addr, I2C_SMBUS_READ, command, I2C_SMBUS_BYTE_DATA, &data)) {
        return -1;
    }
    return data.byte;
}

s32 LinuxI2cDevBackend::write_byte_data(u8 addr, u8 command, u8 value) {
    i2c_smbus_data data;
    data.byte = value;
    return i2c_smbus_xfer(fd, addr, I2C_SMBUS_WRITE, command, I2C_SMBUS_BYTE_DATA, &data);
}

s32 LinuxI2cDevBackend::write_word_data(u8 addr, u8 command, u16 value) {
    i2c_smbus_data data;
    data.word = value;
    return i2c_smbus_xfer(fd, addr, I2C_SMBUS_WRITE, command, I2C_SMBUS_WORD_DATA, &data);
}

std::string LinuxI2cDevBackend::get_device_name() const {
    return device_path;
}

u16 LinuxI2cDevBackend::get_pci_vendor() const {
    return pci_vendor;
}

u16 LinuxI2cDevBackend::get_pci_device() const {
    return pci_device;
}

std::vector<LinuxI2cDevBackend*> enumerate_linux_i2c_hosts() {
    std::vector<LinuxI2cDevBackend*> backends;
    
    const char* driver_path = "/sys/bus/i2c/devices/";
    DIR* dir = opendir(driver_path);
    
    if (!dir) {
        return backends;
    }
    
    struct dirent* ent;
    while ((ent = readdir(dir)) != nullptr) {
        if (ent->d_type != DT_DIR && ent->d_type != DT_LNK) {
            continue;
        }
        
        if (strncmp(ent->d_name, "i2c-", 4) != 0) {
            continue;
        }
        
        char path[1024];
        snprintf(path, sizeof(path), "%s%s", driver_path, ent->d_name);
        
        char* real_path = realpath(path, nullptr);
        if (!real_path) {
            continue;
        }
        
        char pci_path[1024];
        snprintf(pci_path, sizeof(pci_path), "%s/../vendor", real_path);
        
        int vendor_fd = open(pci_path, O_RDONLY);
        u16 pci_vendor = 0;
        if (vendor_fd >= 0) {
            char buff[32];
            ssize_t n = read(vendor_fd, buff, sizeof(buff) - 1);
            if (n > 0) {
                buff[n] = '\0';
                pci_vendor = strtoul(buff, nullptr, 16);
            }
            close(vendor_fd);
        }
        
        snprintf(pci_path, sizeof(pci_path), "%s/../device", real_path);
        int device_fd = open(pci_path, O_RDONLY);
        u16 pci_device = 0;
        if (device_fd >= 0) {
            char buff[32];
            ssize_t n = read(device_fd, buff, sizeof(buff) - 1);
            if (n > 0) {
                buff[n] = '\0';
                pci_device = strtoul(buff, nullptr, 16);
            }
            close(device_fd);
        }
        
        free(real_path);
        
        if ((pci_vendor == 0x8086 && pci_device == 0x7a23) ||
            (pci_vendor == 0x8086 && pci_device == 0xa323) ||
            (pci_vendor == 0x1022 && pci_device == 0x790b)) {
            
            char dev_path[256];
            snprintf(dev_path, sizeof(dev_path), "/dev/%s", ent->d_name);
            
            backends.push_back(new LinuxI2cDevBackend(dev_path, pci_vendor, pci_device));
        }
    }
    
    closedir(dir);
    return backends;
}

#endif

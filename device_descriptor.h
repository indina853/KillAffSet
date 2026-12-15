#pragma once

#include <cstdint>
#include <string>
#include <vector>

typedef uint8_t u8;
typedef uint16_t u16;
typedef int32_t s32;

enum class ControllerType {
    Unknown = 0,
    ENE_8355 = 1,
    ENE_8355_GSKILL = 2,
    ENE_8355_CORSAIR = 3,
    ENE_8355_KINGSTON = 4,
    ENE_8355_CRUCIAL = 5,
};

struct DeviceDescriptor {
    ControllerType type;
    const char* manufacturer;
    const char* model;
    u16 mode_register;
    u16 apply_register;
    u8 apply_value;
    u8 save_value;
    bool byte_swapped_indexing;
    u8 spd_read_addr;
    u8 spd_read_cmd;
};

struct PciIdEntry {
    u16 vendor;
    u16 device;
    ControllerType controller;
    const char* description;
};

class DeviceRegistry {
public:
    static const DeviceDescriptor* get_descriptor(ControllerType type);
    static const PciIdEntry* find_by_pci_id(u16 vendor, u16 device);
    static std::vector<const PciIdEntry*> list_all_pci_ids();
    static bool is_supported_pci_id(u16 vendor, u16 device);
};

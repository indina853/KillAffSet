#include "device_descriptor.h"

namespace {

const DeviceDescriptor ene_8355_gskill = {
    ControllerType::ENE_8355_GSKILL,
    "G.Skill",
    "Trident Z5 RGB DDR5",
    0x8021,
    0x80A0,
    0x01,
    0xAA,
    true,
    0x50,
    0x00,
};

const DeviceDescriptor ene_8355_corsair = {
    ControllerType::ENE_8355_CORSAIR,
    "Corsair",
    "Dominator Platinum RGB DDR5",
    0x8021,
    0x80A0,
    0x01,
    0xAA,
    true,
    0x50,
    0x00,
};

const DeviceDescriptor ene_8355_kingston = {
    ControllerType::ENE_8355_KINGSTON,
    "Kingston",
    "Fury Beast RGB DDR5",
    0x8021,
    0x80A0,
    0x01,
    0xAA,
    true,
    0x50,
    0x00,
};

const DeviceDescriptor ene_8355_crucial = {
    ControllerType::ENE_8355_CRUCIAL,
    "Crucial",
    "Pro DDR5",
    0x8021,
    0x80A0,
    0x01,
    0xAA,
    true,
    0x50,
    0x00,
};

const PciIdEntry pci_ids[] = {
    {0x8086, 0x7a23, ControllerType::ENE_8355_GSKILL, "Intel Raptor Lake SMBus"},
    {0x8086, 0xa323, ControllerType::ENE_8355_GSKILL, "Intel Alder Lake SMBus"},
    {0x8086, 0x43a3, ControllerType::ENE_8355_GSKILL, "Intel Rocket Lake SMBus"},
    {0x8086, 0x06a3, ControllerType::ENE_8355_GSKILL, "Intel Comet Lake SMBus"},
    {0x8086, 0x7d23, ControllerType::ENE_8355_GSKILL, "Intel Meteor Lake SMBus"},
    {0x8086, 0x5123, ControllerType::ENE_8355_GSKILL, "Intel Arrow Lake SMBus"},
    {0x1022, 0x790b, ControllerType::ENE_8355_GSKILL, "AMD Zen 4 FCH SMBus"},
    {0x1022, 0x1480, ControllerType::ENE_8355_GSKILL, "AMD Zen 5 FCH SMBus"},
};

} // namespace

const DeviceDescriptor* DeviceRegistry::get_descriptor(ControllerType type) {
    switch (type) {
        case ControllerType::ENE_8355_GSKILL:
            return &ene_8355_gskill;
        case ControllerType::ENE_8355_CORSAIR:
            return &ene_8355_corsair;
        case ControllerType::ENE_8355_KINGSTON:
            return &ene_8355_kingston;
        case ControllerType::ENE_8355_CRUCIAL:
            return &ene_8355_crucial;
        default:
            return nullptr;
    }
}

const PciIdEntry* DeviceRegistry::find_by_pci_id(u16 vendor, u16 device) {
    for (const auto& entry : pci_ids) {
        if (entry.vendor == vendor && entry.device == device) {
            return &entry;
        }
    }
    return nullptr;
}

std::vector<const PciIdEntry*> DeviceRegistry::list_all_pci_ids() {
    std::vector<const PciIdEntry*> result;
    for (const auto& entry : pci_ids) {
        result.push_back(&entry);
    }
    return result;
}

bool DeviceRegistry::is_supported_pci_id(u16 vendor, u16 device) {
    return find_by_pci_id(vendor, device) != nullptr;
}

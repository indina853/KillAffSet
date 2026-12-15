#ifdef _WIN32

#include "windows_backend.h"
#include <cstdio>
#include <thread>
#include <chrono>

#define SMBHSTSTS 0x00
#define SMBHSTCNT 0x02
#define SMBHSTCMD 0x03
#define SMBHSTADD 0x04
#define SMBHSTDAT0 0x05
#define SMBHSTDAT1 0x06
#define SMBBLKDAT 0x07
#define SMBPEC 0x08
#define SMBAUXSTS 0x0C
#define SMBAUXCTL 0x0D
#define SMLINKPINCTL 0x0E
#define SMBUSPINCTL 0x0F
#define SMBSLVSTS 0x10
#define SMBSLVCMD 0x11
#define SMBNTFDADD 0x14
#define SMBNTFDDAT 0x16

#define SMBHSTSTS_BYTE_DONE 0x80
#define SMBHSTSTS_INUSE_STS 0x40
#define SMBHSTSTS_SMBALERT_STS 0x20
#define SMBHSTSTS_FAILED 0x10
#define SMBHSTSTS_BUS_ERR 0x08
#define SMBHSTSTS_DEV_ERR 0x04
#define SMBHSTSTS_INTR 0x02
#define SMBHSTSTS_HOST_BUSY 0x01

#define SMBHSTCNT_QUICK 0x00
#define SMBHSTCNT_BYTE 0x04
#define SMBHSTCNT_BYTE_DATA 0x08
#define SMBHSTCNT_WORD_DATA 0x0C
#define SMBHSTCNT_PROC_CALL 0x10
#define SMBHSTCNT_BLOCK_DATA 0x14
#define SMBHSTCNT_I2C_BLOCK_DATA 0x18
#define SMBHSTCNT_START 0x40
#define SMBHSTCNT_LAST_BYTE 0x20
#define SMBHSTCNT_KILL 0x02
#define SMBHSTCNT_INTREN 0x01

#define SMBAUXCTL_CRC 0x01
#define SMBAUXCTL_E32B 0x02

#define SMBUSPINCTL_CLK_STS 0x01
#define SMBUSPINCTL_DATA_STS 0x02
#define SMBUSPINCTL_CLK_CTL 0x04

#define PCI_COMMAND 0x04
#define PCI_COMMAND_IO 0x01
#define PCI_SMBHSTCFG 0x40
#define PCI_SMBHSTCFG_HST_EN 0x01
#define PCI_SMBHSTCFG_I2C_EN 0x04
#define PCI_INTEL_SMBBA 0x20
#define PCI_INTEL_SMBBA_MASK 0xFFE0
#define PCI_AMD_SMBBAR 0x90
#define PCI_AMD_SMBBAR_MASK 0xFFFC

WinRing0Backend::WinRing0Backend()
    : dll_handle(nullptr), smbus_mutex(nullptr), mutex_acquired(false), smbus_base(0), pci_vendor(0), pci_device(0), pci_bus_dev_func(0),
      initialize_ols_ptr(nullptr), deinitialize_ols_ptr(nullptr),
      get_dll_status_ptr(nullptr), get_driver_type_ptr(nullptr),
      read_io_port_byte_ptr(nullptr), read_io_port_byte_ex_ptr(nullptr),
      write_io_port_byte_ex_ptr(nullptr), read_io_port_word_ptr(nullptr),
      write_io_port_word_ex_ptr(nullptr), read_pci_config_dword_ptr(nullptr),
      read_pci_config_dword_ex_ptr(nullptr), write_pci_config_dword_ex_ptr(nullptr) {}

WinRing0Backend::~WinRing0Backend() {
    shutdown();
    if (smbus_mutex) {
        CloseHandle(smbus_mutex);
        smbus_mutex = nullptr;
    }
}

bool WinRing0Backend::load_openlibs() {
    dll_handle = LoadLibraryA("WinRing0x64.dll");
    if (!dll_handle) {
        fprintf(stderr, "Failed to load WinRing0x64.dll (error %lu)\n", GetLastError());
        return false;
    }
    
    initialize_ols_ptr = (InitializeOlsFunc)GetProcAddress(dll_handle, "InitializeOls");
    deinitialize_ols_ptr = (DeinitializeOlsFunc)GetProcAddress(dll_handle, "DeinitializeOls");
    get_dll_status_ptr = (GetDllStatusFunc)GetProcAddress(dll_handle, "GetDllStatus");
    get_driver_type_ptr = (GetDriverTypeFunc)GetProcAddress(dll_handle, "GetDriverType");
    read_io_port_byte_ptr = (ReadIoPortByteFunc)GetProcAddress(dll_handle, "ReadIoPortByte");
    read_io_port_byte_ex_ptr = (ReadIoPortByteExFunc)GetProcAddress(dll_handle, "ReadIoPortByteEx");
    write_io_port_byte_ex_ptr = (WriteIoPortByteExFunc)GetProcAddress(dll_handle, "WriteIoPortByteEx");
    read_io_port_word_ptr = (ReadIoPortWordFunc)GetProcAddress(dll_handle, "ReadIoPortWord");
    write_io_port_word_ex_ptr = (WriteIoPortWordExFunc)GetProcAddress(dll_handle, "WriteIoPortWordEx");
    read_pci_config_dword_ptr = (ReadPciConfigDwordFunc)GetProcAddress(dll_handle, "ReadPciConfigDword");
    read_pci_config_dword_ex_ptr = (ReadPciConfigDwordExFunc)GetProcAddress(dll_handle, "ReadPciConfigDwordEx");
    write_pci_config_dword_ex_ptr = (WritePciConfigDwordExFunc)GetProcAddress(dll_handle, "WritePciConfigDwordEx");
    
    if (!initialize_ols_ptr || !read_io_port_byte_ex_ptr || !write_io_port_byte_ex_ptr || 
        !read_pci_config_dword_ptr || !write_pci_config_dword_ex_ptr) {
        fprintf(stderr, "Failed to resolve OpenLibSys functions\n");
        FreeLibrary(dll_handle);
        dll_handle = nullptr;
        return false;
    }
    
    if (!initialize_ols_ptr()) {
        fprintf(stderr, "InitializeOls() failed\n");
        if (get_dll_status_ptr) {
            fprintf(stderr, "DLL Status: 0x%08lX\n", get_dll_status_ptr());
        }
        FreeLibrary(dll_handle);
        dll_handle = nullptr;
        return false;
    }
    
    if (get_dll_status_ptr) {
        DWORD status = get_dll_status_ptr();
        fprintf(stderr, "OpenLibSys initialized: DLL Status=0x%08lX", status);
        if (get_driver_type_ptr) {
            fprintf(stderr, ", Driver Type=%lu", get_driver_type_ptr());
        }
        fprintf(stderr, "\n");
    }
    
    return true;
}

bool WinRing0Backend::find_smbus_controller() {
    const struct {
        u16 vendor;
        u16 device;
        u8 bus;
        u8 dev;
        u8 func;
    } known_controllers[] = {
        {0x8086, 0x7a23, 0, 31, 4},
        {0x8086, 0xa323, 0, 31, 4},
        {0x8086, 0x43a3, 0, 31, 4},
        {0x8086, 0x06a3, 0, 31, 4},
        {0x1022, 0x790b, 0, 20, 0},
    };
    
    for (const auto& ctrl : known_controllers) {
        DWORD pci_addr = (ctrl.bus << 8) | (ctrl.dev << 3) | ctrl.func;
        DWORD vendor_device = read_pci_config_dword_ptr(pci_addr, 0x00);
        
        u16 vendor = vendor_device & 0xFFFF;
        u16 device = (vendor_device >> 16) & 0xFFFF;
        
        if (vendor == ctrl.vendor && device == ctrl.device) {
            pci_vendor = vendor;
            pci_device = device;
            pci_bus_dev_func = pci_addr;
            
            fprintf(stderr, "Found SMBus controller: %04X:%04X at %02X:%02X.%X\n",
                    vendor, device, ctrl.bus, ctrl.dev, ctrl.func);
            
            if (vendor == 0x8086) {
                DWORD base_reg = read_pci_config_dword_ptr(pci_addr, PCI_INTEL_SMBBA);
                smbus_base = base_reg & PCI_INTEL_SMBBA_MASK;
            } else {
                DWORD base_reg = read_pci_config_dword_ptr(pci_addr, PCI_AMD_SMBBAR);
                smbus_base = base_reg & PCI_AMD_SMBBAR_MASK;
            }
            
            if (smbus_base == 0) {
                fprintf(stderr, "Invalid SMBus base address: 0x%04X\n", smbus_base);
                return false;
            }
            
            fprintf(stderr, "SMBus I/O base: 0x%04X\n", smbus_base);
            return true;
        }
    }
    
    fprintf(stderr, "No compatible SMBus controller found in PCI scan\n");
    return false;
}

bool WinRing0Backend::enable_smbus_io() {
    DWORD command_reg;
    if (!read_pci_config_dword_ex_ptr(pci_bus_dev_func, PCI_COMMAND, &command_reg)) {
        fprintf(stderr, "Failed to read PCI command register\n");
        return false;
    }
    
    fprintf(stderr, "PCI Command register: 0x%08lX\n", command_reg);
    
    if (!(command_reg & PCI_COMMAND_IO)) {
        fprintf(stderr, "I/O space disabled, enabling...\n");
        command_reg |= PCI_COMMAND_IO;
        if (!write_pci_config_dword_ex_ptr(pci_bus_dev_func, PCI_COMMAND, command_reg)) {
            fprintf(stderr, "Failed to enable I/O space\n");
            return false;
        }
        fprintf(stderr, "I/O space enabled\n");
    }
    
    write_io_port_byte_ex_ptr(smbus_base + SMBHSTSTS, 0xFF);
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    
    recover_bus();
    
    return true;
}

bool WinRing0Backend::recover_bus() {
    BYTE pin = read_io_port_byte_ptr(smbus_base + SMBUSPINCTL);
    BYTE original_pin = pin;
    
    if ((pin & SMBUSPINCTL_DATA_STS) && (pin & SMBUSPINCTL_CLK_STS)) {
        return true;
    }
    
    fprintf(stderr, "SMBus line stuck (PINCTL=0x%02X), recovering...\n", pin);
    
    for (int i = 0; i < 16; i++) {
        write_io_port_byte_ex_ptr(smbus_base + SMBUSPINCTL, SMBUSPINCTL_CLK_CTL);
        std::this_thread::sleep_for(std::chrono::microseconds(50));
        write_io_port_byte_ex_ptr(smbus_base + SMBUSPINCTL, 0x00);
        std::this_thread::sleep_for(std::chrono::microseconds(50));
        
        pin = read_io_port_byte_ptr(smbus_base + SMBUSPINCTL);
        if ((pin & SMBUSPINCTL_DATA_STS) && (pin & SMBUSPINCTL_CLK_STS)) {
            break;
        }
    }
    
    write_io_port_byte_ex_ptr(smbus_base + SMBUSPINCTL, 0x00);
    std::this_thread::sleep_for(std::chrono::microseconds(50));
    
    pin = read_io_port_byte_ptr(smbus_base + SMBUSPINCTL);
    bool lines_free = (pin & SMBUSPINCTL_DATA_STS) && (pin & SMBUSPINCTL_CLK_STS);
    
    if (!lines_free) {
        write_io_port_byte_ex_ptr(smbus_base + SMBHSTCNT, SMBHSTCNT_KILL);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        write_io_port_byte_ex_ptr(smbus_base + SMBHSTCNT, 0x00);
        write_io_port_byte_ex_ptr(smbus_base + SMBHSTSTS, 0xFF);
        pin = read_io_port_byte_ptr(smbus_base + SMBUSPINCTL);
        lines_free = (pin & SMBUSPINCTL_DATA_STS) && (pin & SMBUSPINCTL_CLK_STS);
        if (!lines_free) {
            write_io_port_byte_ex_ptr(smbus_base + SMBUSPINCTL, original_pin);
        }
    }
    
    fprintf(stderr, "SMBus after recovery: PINCTL=0x%02X\n", pin);
    return lines_free;
}

bool WinRing0Backend::clear_host_status() {
    BYTE status = read_io_port_byte_ptr(smbus_base + SMBHSTSTS);
    
    if (status & (SMBHSTSTS_INTR | SMBHSTSTS_DEV_ERR | SMBHSTSTS_BUS_ERR | 
                  SMBHSTSTS_FAILED | SMBHSTSTS_BYTE_DONE)) {
        write_io_port_byte_ex_ptr(smbus_base + SMBHSTSTS, status);
        std::this_thread::sleep_for(std::chrono::microseconds(100));
    }
    
    return true;
}

bool WinRing0Backend::wait_host_ready() {
    for (int i = 0; i < 500; i++) {
        BYTE status = read_io_port_byte_ptr(smbus_base + SMBHSTSTS);
        
        if (!(status & SMBHSTSTS_HOST_BUSY)) {
            if (status & SMBHSTSTS_INUSE_STS) {
                write_io_port_byte_ex_ptr(smbus_base + SMBHSTSTS, SMBHSTSTS_INUSE_STS);
                std::this_thread::sleep_for(std::chrono::microseconds(100));
            }
            
            if (status & (SMBHSTSTS_INTR | SMBHSTSTS_DEV_ERR | SMBHSTSTS_BUS_ERR | 
                          SMBHSTSTS_FAILED | SMBHSTSTS_BYTE_DONE)) {
                write_io_port_byte_ex_ptr(smbus_base + SMBHSTSTS, status);
                std::this_thread::sleep_for(std::chrono::microseconds(100));
            }
            
            return true;
        }
        
        std::this_thread::sleep_for(std::chrono::microseconds(500));
    }
    
    fprintf(stderr, "SMBus host busy timeout\n");
    return false;
}

bool WinRing0Backend::initialize() {
    if (!smbus_mutex) {
        smbus_mutex = CreateMutexA(nullptr, FALSE, "Global\\Access_SMBUS.HTP.Method");
    }
    if (smbus_mutex && !mutex_acquired) {
        DWORD wait_result = WaitForSingleObject(smbus_mutex, 5000);
        if (wait_result == WAIT_OBJECT_0 || wait_result == WAIT_ABANDONED) {
            mutex_acquired = true;
        } else {
            fprintf(stderr, "SMBus mutex wait failed/timeout (result=%lu)\n", wait_result);
            return false;
        }
    }
    
    if (!load_openlibs()) {
        return false;
    }
    
    if (!find_smbus_controller()) {
        return false;
    }
    
    if (!enable_smbus_io()) {
        return false;
    }
    
    return true;
}

void WinRing0Backend::shutdown() {
    if (dll_handle) {
        if (deinitialize_ols_ptr) {
            deinitialize_ols_ptr();
        }
        FreeLibrary(dll_handle);
        dll_handle = nullptr;
    }
    if (smbus_mutex && mutex_acquired) {
        ReleaseMutex(smbus_mutex);
        mutex_acquired = false;
    }
}

s32 WinRing0Backend::read_byte(u8 addr) {
    if (!wait_host_ready()) {
        return -1;
    }
    
    write_io_port_byte_ex_ptr(smbus_base + SMBHSTADD, (addr << 1) | 0x01);
    write_io_port_byte_ex_ptr(smbus_base + SMBHSTCMD, 0x00);
    write_io_port_byte_ex_ptr(smbus_base + SMBHSTCNT, SMBHSTCNT_START | SMBHSTCNT_BYTE);
    
    for (int i = 0; i < 500; i++) {
        BYTE status = read_io_port_byte_ptr(smbus_base + SMBHSTSTS);
        
        if (status & SMBHSTSTS_INTR) {
            BYTE data = read_io_port_byte_ptr(smbus_base + SMBHSTDAT0);
            write_io_port_byte_ex_ptr(smbus_base + SMBHSTSTS, status);
            return data;
        }
        
        if (status & (SMBHSTSTS_FAILED | SMBHSTSTS_BUS_ERR | SMBHSTSTS_DEV_ERR)) {
            write_io_port_byte_ex_ptr(smbus_base + SMBHSTSTS, status);
            return -1;
        }
        
        std::this_thread::sleep_for(std::chrono::microseconds(500));
    }
    
    return -1;
}

s32 WinRing0Backend::read_byte_data(u8 addr, u8 command) {
    if (!wait_host_ready()) {
        return -1;
    }
    
    write_io_port_byte_ex_ptr(smbus_base + SMBHSTADD, (addr << 1) | 0x01);
    write_io_port_byte_ex_ptr(smbus_base + SMBHSTCMD, command);
    write_io_port_byte_ex_ptr(smbus_base + SMBHSTCNT, SMBHSTCNT_START | SMBHSTCNT_BYTE_DATA);
    
    for (int i = 0; i < 500; i++) {
        BYTE status = read_io_port_byte_ptr(smbus_base + SMBHSTSTS);
        
        if (status & SMBHSTSTS_INTR) {
            BYTE data = read_io_port_byte_ptr(smbus_base + SMBHSTDAT0);
            write_io_port_byte_ex_ptr(smbus_base + SMBHSTSTS, status);
            return data;
        }
        
        if (status & (SMBHSTSTS_FAILED | SMBHSTSTS_BUS_ERR | SMBHSTSTS_DEV_ERR)) {
            write_io_port_byte_ex_ptr(smbus_base + SMBHSTSTS, status);
            return -1;
        }
        
        std::this_thread::sleep_for(std::chrono::microseconds(500));
    }
    
    return -1;
}

s32 WinRing0Backend::write_byte_data(u8 addr, u8 command, u8 value) {
    if (!wait_host_ready()) {
        return -1;
    }
    
    write_io_port_byte_ex_ptr(smbus_base + SMBHSTADD, (addr << 1) | 0x00);
    write_io_port_byte_ex_ptr(smbus_base + SMBHSTCMD, command);
    write_io_port_byte_ex_ptr(smbus_base + SMBHSTDAT0, value);
    write_io_port_byte_ex_ptr(smbus_base + SMBHSTCNT, SMBHSTCNT_START | SMBHSTCNT_BYTE_DATA);
    
    for (int i = 0; i < 500; i++) {
        BYTE status = read_io_port_byte_ptr(smbus_base + SMBHSTSTS);
        
        if (status & SMBHSTSTS_INTR) {
            write_io_port_byte_ex_ptr(smbus_base + SMBHSTSTS, status);
            return 0;
        }
        
        if (status & (SMBHSTSTS_FAILED | SMBHSTSTS_BUS_ERR | SMBHSTSTS_DEV_ERR)) {
            write_io_port_byte_ex_ptr(smbus_base + SMBHSTSTS, status);
            return -1;
        }
        
        std::this_thread::sleep_for(std::chrono::microseconds(500));
    }
    
    return -1;
}

s32 WinRing0Backend::write_word_data(u8 addr, u8 command, u16 value) {
    if (!wait_host_ready()) {
        return -1;
    }
    
    write_io_port_byte_ex_ptr(smbus_base + SMBHSTADD, (addr << 1) | 0x00);
    write_io_port_byte_ex_ptr(smbus_base + SMBHSTCMD, command);
    write_io_port_byte_ex_ptr(smbus_base + SMBHSTDAT0, value & 0xFF);
    write_io_port_byte_ex_ptr(smbus_base + SMBHSTDAT1, (value >> 8) & 0xFF);
    write_io_port_byte_ex_ptr(smbus_base + SMBHSTCNT, SMBHSTCNT_START | SMBHSTCNT_WORD_DATA);
    
    for (int i = 0; i < 500; i++) {
        BYTE status = read_io_port_byte_ptr(smbus_base + SMBHSTSTS);
        
        if (status & SMBHSTSTS_INTR) {
            write_io_port_byte_ex_ptr(smbus_base + SMBHSTSTS, status);
            return 0;
        }
        
        if (status & (SMBHSTSTS_FAILED | SMBHSTSTS_BUS_ERR | SMBHSTSTS_DEV_ERR)) {
            write_io_port_byte_ex_ptr(smbus_base + SMBHSTSTS, status);
            return -1;
        }
        
        std::this_thread::sleep_for(std::chrono::microseconds(500));
    }
    
    return -1;
}

void WinRing0Backend::dump_diagnostics() {
    DWORD hostc = read_pci_config_dword_ptr(pci_bus_dev_func, 0x40);
    fprintf(stderr, "PCI HOSTC (0x40): 0x%08lX\n", hostc);
    fprintf(stderr, "IO regs:");
    for (u16 off = 0; off < 0x18; off++) {
        BYTE val = read_io_port_byte_ptr(smbus_base + off);
        fprintf(stderr, " %02X=%02X", off, val);
    }
    fprintf(stderr, "\n");

    DWORD pciconf_04 = read_pci_config_dword_ptr(pci_bus_dev_func, 0x04);
    DWORD pciconf_10 = read_pci_config_dword_ptr(pci_bus_dev_func, 0x10);
    DWORD pciconf_14 = read_pci_config_dword_ptr(pci_bus_dev_func, 0x14);
    DWORD pciconf_20 = read_pci_config_dword_ptr(pci_bus_dev_func, 0x20);
    fprintf(stderr, "PCI 04=%08lX 10=%08lX 14=%08lX 20=%08lX\n", pciconf_04, pciconf_10, pciconf_14, pciconf_20);

    write_io_port_byte_ex_ptr(smbus_base + SMBHSTCNT, SMBHSTCNT_KILL);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    write_io_port_byte_ex_ptr(smbus_base + SMBHSTCNT, 0x00);
    write_io_port_byte_ex_ptr(smbus_base + SMBHSTSTS, 0xFF);
    write_io_port_byte_ex_ptr(smbus_base + SMBAUXCTL, 0x00);
    write_io_port_byte_ex_ptr(smbus_base + SMBAUXSTS, 0xFF);
    std::this_thread::sleep_for(std::chrono::milliseconds(5));

    BYTE sts_after_kill = read_io_port_byte_ptr(smbus_base + SMBHSTSTS);
    BYTE aux_after_kill = read_io_port_byte_ptr(smbus_base + SMBAUXSTS);
    fprintf(stderr, "After KILL+clear: HSTSTS=0x%02X AUXSTS=0x%02X\n", sts_after_kill, aux_after_kill);

    const u8 probe_addrs[] = {0x50, 0x51, 0x52, 0x53, 0x70, 0x71, 0x72, 0x73};
    for (u8 addr : probe_addrs) {
        if (!wait_host_ready()) {
            continue;
        }
        write_io_port_byte_ex_ptr(smbus_base + SMBHSTADD, (addr << 1) | 0x01);
        write_io_port_byte_ex_ptr(smbus_base + SMBHSTCNT, SMBHSTCNT_START | SMBHSTCNT_QUICK);
        BYTE qsts = 0;
        for (int i = 0; i < 200; i++) {
            qsts = read_io_port_byte_ptr(smbus_base + SMBHSTSTS);
            if (!(qsts & SMBHSTSTS_HOST_BUSY)) {
                break;
            }
            std::this_thread::sleep_for(std::chrono::microseconds(200));
        }
        write_io_port_byte_ex_ptr(smbus_base + SMBHSTSTS, qsts);
        fprintf(stderr, "QUICK(R) 0x%02X -> sts=0x%02X\n", addr, qsts);
    }

    for (u8 addr : probe_addrs) {
        if (!wait_host_ready()) {
            continue;
        }
        write_io_port_byte_ex_ptr(smbus_base + SMBHSTADD, (addr << 1) | 0x00);
        write_io_port_byte_ex_ptr(smbus_base + SMBHSTCNT, SMBHSTCNT_START | SMBHSTCNT_QUICK);
        BYTE qsts = 0;
        for (int i = 0; i < 200; i++) {
            qsts = read_io_port_byte_ptr(smbus_base + SMBHSTSTS);
            if (!(qsts & SMBHSTSTS_HOST_BUSY)) {
                break;
            }
            std::this_thread::sleep_for(std::chrono::microseconds(200));
        }
        write_io_port_byte_ex_ptr(smbus_base + SMBHSTSTS, qsts);
        fprintf(stderr, "QUICK(W) 0x%02X -> sts=0x%02X\n", addr, qsts);
    }
}

std::string WinRing0Backend::get_device_name() const {
    char name[64];
    snprintf(name, sizeof(name), "SMBus@0x%04X", smbus_base);
    return name;
}

u16 WinRing0Backend::get_pci_vendor() const {
    return pci_vendor;
}

u16 WinRing0Backend::get_pci_device() const {
    return pci_device;
}

#endif
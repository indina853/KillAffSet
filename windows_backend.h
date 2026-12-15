#pragma once

#include "smbus_backend.h"

#ifdef _WIN32

#include <string>
#include <windows.h>

class WinRing0Backend : public SMBusBackend {
private:
    HMODULE dll_handle;
    HANDLE smbus_mutex;
    bool mutex_acquired;
    u16 smbus_base;
    u16 pci_vendor;
    u16 pci_device;
    u32 pci_bus_dev_func;
    
    typedef BOOL (__stdcall *InitializeOlsFunc)();
    typedef VOID (__stdcall *DeinitializeOlsFunc)();
    typedef DWORD (__stdcall *GetDllStatusFunc)();
    typedef DWORD (__stdcall *GetDriverTypeFunc)();
    typedef BYTE (__stdcall *ReadIoPortByteFunc)(WORD port);
    typedef BOOL (__stdcall *ReadIoPortByteExFunc)(WORD port, PBYTE value);
    typedef BOOL (__stdcall *WriteIoPortByteExFunc)(WORD port, BYTE value);
    typedef WORD (__stdcall *ReadIoPortWordFunc)(WORD port);
    typedef BOOL (__stdcall *WriteIoPortWordExFunc)(WORD port, WORD value);
    typedef DWORD (__stdcall *ReadPciConfigDwordFunc)(DWORD pciAddress, BYTE regAddress);
    typedef BOOL (__stdcall *ReadPciConfigDwordExFunc)(DWORD pciAddress, DWORD regAddress, PDWORD value);
    typedef BOOL (__stdcall *WritePciConfigDwordExFunc)(DWORD pciAddress, DWORD regAddress, DWORD value);
    
    InitializeOlsFunc initialize_ols_ptr;
    DeinitializeOlsFunc deinitialize_ols_ptr;
    GetDllStatusFunc get_dll_status_ptr;
    GetDriverTypeFunc get_driver_type_ptr;
    ReadIoPortByteFunc read_io_port_byte_ptr;
    ReadIoPortByteExFunc read_io_port_byte_ex_ptr;
    WriteIoPortByteExFunc write_io_port_byte_ex_ptr;
    ReadIoPortWordFunc read_io_port_word_ptr;
    WriteIoPortWordExFunc write_io_port_word_ex_ptr;
    ReadPciConfigDwordFunc read_pci_config_dword_ptr;
    ReadPciConfigDwordExFunc read_pci_config_dword_ex_ptr;
    WritePciConfigDwordExFunc write_pci_config_dword_ex_ptr;
    
    bool load_openlibs();
    bool find_smbus_controller();
    bool enable_smbus_io();
    bool recover_bus();
    bool wait_host_ready();
    bool clear_host_status();
    
public:
    WinRing0Backend();
    ~WinRing0Backend() override;
    
    bool initialize() override;
    void shutdown() override;
    
    s32 read_byte(u8 addr) override;
    s32 read_byte_data(u8 addr, u8 command) override;
    s32 write_byte_data(u8 addr, u8 command, u8 value) override;
    s32 write_word_data(u8 addr, u8 command, u16 value) override;
    void dump_diagnostics() override;
    
    std::string get_device_name() const override;
    u16 get_pci_vendor() const override;
    u16 get_pci_device() const override;
};

#endif

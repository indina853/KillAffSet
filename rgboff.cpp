#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <vector>
#include <string>

#include "smbus_backend.h"

#ifdef __linux__
#include "linux_backend.h"
#endif

#ifdef _WIN32
#include "windows_backend.h"
#endif

void print_usage(const char* prog) {
    fprintf(stderr, "Usage: %s <command> [options]\n", prog);
    fprintf(stderr, "\nCommands:\n");
    fprintf(stderr, "  probe              Scan for DIMMs with RGB controllers\n");
    fprintf(stderr, "  scan               Scan SMBus addresses without writes\n");
    fprintf(stderr, "  read               Read current mode from all DIMMs\n");
    fprintf(stderr, "  mode <0|1>         Set mode (0=off, 1=on)\n");
    fprintf(stderr, "  set --mode <N>     Set specific mode value (0-255)\n");
    fprintf(stderr, "  apply              Send apply command to all DIMMs\n");
    fprintf(stderr, "  save --force       Save current mode to non-volatile storage\n");
    fprintf(stderr, "\nOptions:\n");
    fprintf(stderr, "  --addr <0xNN>      Target specific DIMM address\n");
    fprintf(stderr, "\nReturn codes:\n");
    fprintf(stderr, "  0 = success\n");
    fprintf(stderr, "  1 = usage error\n");
    fprintf(stderr, "  2 = no SMBus host found\n");
    fprintf(stderr, "  3 = no DIMMs detected / NACK\n");
    fprintf(stderr, "  4 = verification failed\n");
}

int main(int argc, char** argv) {
    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }
    
    std::string command = argv[1];
    s32 target_addr = -1;
    s32 mode_value = -1;
    bool force = false;
    
    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--addr") == 0 && i + 1 < argc) {
            target_addr = (s32)strtoul(argv[i + 1], nullptr, 16);
            i++;
        } else if (strcmp(argv[i], "--mode") == 0 && i + 1 < argc) {
            mode_value = atoi(argv[i + 1]);
            i++;
        } else if (strcmp(argv[i], "--force") == 0) {
            force = true;
        } else if (command == "mode" && mode_value == -1) {
            mode_value = atoi(argv[i]);
        }
    }
    
    if (target_addr >= 0 && (target_addr < 0x08 || target_addr > 0x77)) {
        fprintf(stderr, "Error: --addr must be in range 0x08-0x77\n");
        return 1;
    }
    
    if ((command == "mode" || command == "set") &&
        (mode_value < 0 || mode_value > 255)) {
        fprintf(stderr, "Error: mode must be in range 0-255\n");
        return 1;
    }
    
    if (command == "save" && !force) {
        fprintf(stderr, "Refusing to write non-volatile storage without --force\n");
        fprintf(stderr, "save persists the current mode to the DIMM controller\n");
        return 1;
    }
    
    if (command == "set" && mode_value < 0) {
        fprintf(stderr, "Error: set requires --mode <N>\n");
        return 1;
    }
    
    std::vector<SMBusBackend*> backends;
    
#ifdef __linux__
    backends = enumerate_linux_i2c_hosts();
#endif
    
#ifdef _WIN32
    WinRing0Backend* win_backend = new WinRing0Backend();
    if (win_backend->initialize()) {
        backends.push_back(win_backend);
    } else {
        delete win_backend;
    }
#endif
    
    if (backends.empty()) {
        fprintf(stderr, "Error: No SMBus host controller found\n");
        fprintf(stderr, "Linux: Check i2c-dev and i2c_i801/piix4 modules loaded\n");
        fprintf(stderr, "Windows: Check WinRing0x64.dll present and HVCI disabled\n");
        return 2;
    }
    
    bool found_dimms = false;
    int ret = 0;
    
    for (auto* backend : backends) {
        fprintf(stderr, "Host: %s (PCI %04x:%04x)\n",
                backend->get_device_name().c_str(),
                backend->get_pci_vendor(),
                backend->get_pci_device());
        
        TridentZ5Device device(backend);
        
        if (command == "probe") {
            if (device.probe_dimms()) {
                found_dimms = true;
                auto dimms = device.get_detected_dimms();
                fprintf(stderr, "Found %zu DIMM(s) with RGB: ", dimms.size());
                for (u8 addr : dimms) {
                    fprintf(stderr, "0x%02x ", addr);
                }
                fprintf(stderr, "\n");
            }
        } else if (command == "scan") {
            auto addresses = device.scan_addresses(0x50, 0x77);
            fprintf(stderr, "ACK addresses: ");
            for (u8 addr : addresses) {
                fprintf(stderr, "0x%02x ", addr);
            }
            fprintf(stderr, "\n");
            found_dimms = !addresses.empty();
        } else if (command == "diag") {
            backend->dump_diagnostics();
            found_dimms = true;
        } else if (command == "read") {
            if (device.probe_dimms()) {
                auto dimms = device.get_detected_dimms();
                bool matched = false;
                for (u8 addr : dimms) {
                    if (target_addr >= 0 && addr != (u8)target_addr) {
                        continue;
                    }
                    matched = true;
                    s32 mode = device.read_mode(addr);
                    if (mode >= 0) {
                        fprintf(stderr, "DIMM 0x%02x: mode=%d\n", addr, mode);
                    } else {
                        fprintf(stderr, "DIMM 0x%02x: read failed\n", addr);
                        ret = 3;
                    }
                }
                if (target_addr >= 0 && !matched) {
                    fprintf(stderr, "Error: no DIMM at address 0x%02x\n", target_addr);
                    ret = 3;
                }
                found_dimms = !dimms.empty();
            }
        } else if (command == "mode" || command == "set") {
            if (mode_value < 0) {
                fprintf(stderr, "Error: mode value required\n");
                ret = 1;
                break;
            }
            
            if (device.probe_dimms()) {
                auto dimms = device.get_detected_dimms();
                bool matched = false;
                for (u8 addr : dimms) {
                    if (target_addr >= 0 && addr != (u8)target_addr) {
                        continue;
                    }
                    matched = true;
                    fprintf(stderr, "DIMM 0x%02x: setting mode=%d...", addr, mode_value);
                    if (device.write_mode(addr, (u8)mode_value)) {
                        fprintf(stderr, " OK\n");
                    } else {
                        fprintf(stderr, " FAILED\n");
                        ret = 4;
                    }
                }
                if (target_addr >= 0 && !matched) {
                    fprintf(stderr, "Error: no DIMM at address 0x%02x\n", target_addr);
                    ret = 3;
                }
                found_dimms = !dimms.empty();
            }
        } else if (command == "apply") {
            if (device.probe_dimms()) {
                auto dimms = device.get_detected_dimms();
                bool matched = false;
                for (u8 addr : dimms) {
                    if (target_addr >= 0 && addr != (u8)target_addr) {
                        continue;
                    }
                    matched = true;
                    fprintf(stderr, "DIMM 0x%02x: applying...", addr);
                    if (device.apply_mode(addr)) {
                        fprintf(stderr, " OK\n");
                    } else {
                        fprintf(stderr, " FAILED\n");
                        ret = 4;
                    }
                }
                if (target_addr >= 0 && !matched) {
                    fprintf(stderr, "Error: no DIMM at address 0x%02x\n", target_addr);
                    ret = 3;
                }
                found_dimms = !dimms.empty();
            }
        } else if (command == "save") {
            fprintf(stderr, "save writes current mode to the DIMM non-volatile storage\n");
            
            if (device.probe_dimms()) {
                auto dimms = device.get_detected_dimms();
                bool matched = false;
                for (u8 addr : dimms) {
                    if (target_addr >= 0 && addr != (u8)target_addr) {
                        continue;
                    }
                    matched = true;
                    fprintf(stderr, "DIMM 0x%02x: saving to NV...", addr);
                    if (device.save_mode(addr)) {
                        fprintf(stderr, " OK\n");
                    } else {
                        fprintf(stderr, " FAILED\n");
                        ret = 4;
                    }
                }
                if (target_addr >= 0 && !matched) {
                    fprintf(stderr, "Error: no DIMM at address 0x%02x\n", target_addr);
                    ret = 3;
                }
                found_dimms = !dimms.empty();
            }
        } else {
            fprintf(stderr, "Error: unknown command '%s'\n", command.c_str());
            print_usage(argv[0]);
            ret = 1;
            break;
        }
        
        backend->shutdown();
    }
    
    for (auto* backend : backends) {
        delete backend;
    }
    
    if (!found_dimms && ret == 0 && command != "probe") {
        fprintf(stderr, "Error: No RGB DIMMs detected\n");
        ret = 3;
    }
    
    return ret;
}

// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/crt_preference.h"
#include "app/save_store.h"
#include <iostream>
#include <stdexcept>

namespace psmodern::app {
bool load_crt_preference(const std::filesystem::path& folder) {
    const auto path=folder/"crt.txt";
    try {
        if (!std::filesystem::exists(path)) return false;
        const auto text=read_text_file(path,64,"CRT preference");
        if (text=="psmodern-crt 1\non\n" || text=="psmodern-crt 1\r\non\r\n") return true;
        if (text=="psmodern-crt 1\noff\n" || text=="psmodern-crt 1\r\noff\r\n") return false;
        throw std::runtime_error("Unrecognized CRT preference in crt.txt.");
    } catch (const std::exception& error) {
        std::cerr<<"Starting with CRT off: "<<error.what()<<'\n';
        return false;
    }
}

void save_crt_preference(const std::filesystem::path& folder,bool enabled) {
    atomic_text(folder/"crt.txt",enabled ? "psmodern-crt 1\non\n" : "psmodern-crt 1\noff\n");
}
}

// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/ember_adrenalin_read.h"

#include "common/logging.h"

#if defined(_WIN32) && defined(_MSC_VER)

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <future>
#include <memory>
#include <thread>
#include <vector>

#include <windows.h>
#include <shellapi.h>

#include "ADLX.h"
#include "I3DSettings1.h"

namespace Ember::Adrenalin {
namespace {

// ---- All programs: ADLX, AMD's public interface.

template <typename T>
std::optional<s32> Enabled(const T& setting) {
    adlx_bool supported = false;
    adlx_bool enabled = false;
    if (!setting || ADLX_FAILED(setting->IsSupported(&supported)) || !supported ||
        ADLX_FAILED(setting->IsEnabled(&enabled))) {
        return std::nullopt;
    }
    return enabled ? 1 : 0;
}

std::optional<s32> Number(ADLX_RESULT result, adlx_int value) {
    return ADLX_SUCCEEDED(result) ? std::optional<s32>{value} : std::nullopt;
}

bool ReadEverywhere(State& state, const std::string& gpu_name) {
    const HMODULE library =
        LoadLibraryExW(ADLX_DLL_NAMEW, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (library == nullptr) {
        return false;
    }
    // The library stays loaded: it has threads of its own.
    const auto version_of = reinterpret_cast<ADLXQueryFullVersion_Fn>(
        GetProcAddress(library, ADLX_QUERY_FULL_VERSION_FUNCTION_NAME));
    const auto initialize = reinterpret_cast<ADLXInitialize_Fn>(
        GetProcAddress(library, ADLX_INIT_FUNCTION_NAME));
    const auto terminate = reinterpret_cast<ADLXTerminate_Fn>(
        GetProcAddress(library, ADLX_TERMINATE_FUNCTION_NAME));
    adlx_uint64 version = 0;
    adlx::IADLXSystem* system = nullptr;
    if (version_of == nullptr || initialize == nullptr || terminate == nullptr ||
        ADLX_FAILED(version_of(&version)) || ADLX_FAILED(initialize(version, &system)) ||
        system == nullptr) {
        return false;
    }
    bool read = false;
    {
        adlx::IADLXGPUListPtr cards;
        adlx::IADLX3DSettingsServicesPtr services;
        adlx::IADLXGPUPtr card;
        if (ADLX_SUCCEEDED(system->GetGPUs(&cards)) && cards &&
            ADLX_SUCCEEDED(system->Get3DSettingsServices(&services)) && services) {
            for (adlx_uint i = cards->Begin(); i != cards->End(); ++i) {
                adlx::IADLXGPUPtr one;
                const char* name = nullptr;
                if (ADLX_FAILED(cards->At(i, &one)) || !one) {
                    continue;
                }
                one->Name(&name);
                if (!card || (name != nullptr && gpu_name.find(name) != std::string::npos)) {
                    card = one;
                }
            }
        }
        if (card) {
            read = true;
            adlx_int number = 0;
            if (adlx::IADLX3DAntiLagPtr x; ADLX_SUCCEEDED(services->GetAntiLag(card, &x))) {
                state.anti_lag.everywhere = Enabled(x);
            }
            if (adlx::IADLX3DChillPtr x; ADLX_SUCCEEDED(services->GetChill(card, &x)) && x) {
                state.chill.everywhere = Enabled(x);
                state.chill_low.everywhere = Number(x->GetMinFPS(&number), number);
                state.chill_high.everywhere = Number(x->GetMaxFPS(&number), number);
            }
            if (adlx::IADLX3DEnhancedSyncPtr x;
                ADLX_SUCCEEDED(services->GetEnhancedSync(card, &x))) {
                state.enhanced_sync.everywhere = Enabled(x);
            }
            if (adlx::IADLX3DWaitForVerticalRefreshPtr x;
                ADLX_SUCCEEDED(services->GetWaitForVerticalRefresh(card, &x)) && x) {
                ADLX_WAIT_FOR_VERTICAL_REFRESH_MODE mode{};
                if (ADLX_SUCCEEDED(x->GetMode(&mode))) {
                    state.vertical_refresh.everywhere = static_cast<s32>(mode);
                }
            }
            if (adlx::IADLX3DFrameRateTargetControlPtr x;
                ADLX_SUCCEEDED(services->GetFrameRateTargetControl(card, &x)) && x) {
                if (const auto on = Enabled(x)) {
                    const auto fps = Number(x->GetFPS(&number), number);
                    state.frame_limit.everywhere = *on != 0 ? fps : std::optional<s32>{0};
                }
            }
            if (adlx::IADLX3DImageSharpeningPtr x;
                ADLX_SUCCEEDED(services->GetImageSharpening(card, &x)) && x) {
                state.sharpening.everywhere = Enabled(x);
                state.sharpening_percent.everywhere = Number(x->GetSharpness(&number), number);
            }
            if (adlx::IADLX3DRadeonSuperResolutionPtr x;
                ADLX_SUCCEEDED(services->GetRadeonSuperResolution(&x))) {
                state.super_resolution.everywhere = Enabled(x);
            }
            if (const adlx::IADLX3DSettingsServices1Ptr more(services); more) {
                if (adlx::IADLX3DAMDFluidMotionFramesPtr x;
                    ADLX_SUCCEEDED(more->GetAMDFluidMotionFrames(&x))) {
                    state.fluid_motion.everywhere = Enabled(x);
                }
            }
        }
    }
    terminate();
    return read;
}

/// ADLX can only empty the shader cache; whether it is on is a value of the driver's in the
/// registry, text in a binary value: "0" off, "1" AMD optimized, "2" on.
std::optional<s32> ShaderCacheEverywhere(const std::string& gpu_name) {
    constexpr wchar_t Cards[] =
        L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}";
    for (int i = 0; i < 32; ++i) {
        wchar_t path[200];
        swprintf_s(path, L"%s\\%04d", Cards, i);
        char name[256]{};
        DWORD size = sizeof(name) - 1;
        wchar_t wide[256]{};
        DWORD wide_size = sizeof(wide) - sizeof(wchar_t);
        if (RegGetValueW(HKEY_LOCAL_MACHINE, path, L"DriverDesc", RRF_RT_REG_SZ, nullptr, wide,
                         &wide_size) != ERROR_SUCCESS) {
            continue;
        }
        WideCharToMultiByte(CP_UTF8, 0, wide, -1, name, static_cast<int>(size), nullptr, nullptr);
        if (name[0] == 0 || gpu_name.find(name) == std::string::npos) {
            continue;
        }
        wcscat_s(path, L"\\UMD");
        char16_t text[16]{};
        size = sizeof(text) - sizeof(char16_t);
        if (RegGetValueW(HKEY_LOCAL_MACHINE, path, L"ShaderCache", RRF_RT_REG_BINARY | RRF_RT_REG_SZ,
                         nullptr, text, &size) == ERROR_SUCCESS) {
            return OwnValue(text);
        }
    }
    return std::nullopt;
}

// ---- This program: the application profiles of ADL, AMD's older public interface, which AMD
// Software keeps its game list's settings in. Declarations after AMD's adl_structures.h.

constexpr int NameLength = 64; // ADL_APP_PROFILE_PROPERTY_LENGTH

struct Property {
    char name[NameLength];
    int type;
    int size;
    // `size` bytes follow, then the next property.
};
struct Profile {
    int count;
    // The properties follow.
};
static_assert(sizeof(Property) == NameLength + 8 && sizeof(Profile) == 4);

/// ADL has the caller allocate what it returns.
std::vector<void*> allocations;
void* __stdcall Allocate(int size) {
    void* const memory = std::calloc(1, size > 0 ? static_cast<size_t>(size) : 1);
    allocations.push_back(memory);
    return memory;
}

bool ReadOwn(State& state, const std::wstring& program) {
    const HMODULE library = LoadLibraryExW(L"atiadlxx.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (library == nullptr) {
        return false;
    }
    using Context = void*;
    const auto create = reinterpret_cast<int(__cdecl*)(void*(__stdcall*)(int), int, Context*)>(
        GetProcAddress(library, "ADL2_Main_Control_Create"));
    const auto destroy = reinterpret_cast<int(__cdecl*)(Context)>(
        GetProcAddress(library, "ADL2_Main_Control_Destroy"));
    const auto load = reinterpret_cast<int(__cdecl*)(Context)>(
        GetProcAddress(library, "ADL2_ApplicationProfiles_User_Load"));
    const auto unload = reinterpret_cast<int(__cdecl*)(Context)>(
        GetProcAddress(library, "ADL2_ApplicationProfiles_User_Unload"));
    const auto find = reinterpret_cast<int(__cdecl*)(Context, const wchar_t*, const wchar_t*,
                                                     const wchar_t*, const wchar_t*, Profile**)>(
        GetProcAddress(library, "ADL2_ApplicationProfiles_ProfileOfAnApplicationX2_Search"));
    Context context = nullptr;
    if (create == nullptr || destroy == nullptr || load == nullptr || unload == nullptr ||
        find == nullptr || create(Allocate, 1, &context) != 0) {
        return false;
    }
    Profile* profile = nullptr;
    const bool loaded = load(context) == 0;
    if (loaded && find(context, program.c_str(), L"", L"", L"3D_User", &profile) == 0 &&
        profile != nullptr) {
        state.own_entry = true;
        const std::byte* at = reinterpret_cast<const std::byte*>(profile) + sizeof(Profile);
        for (int i = 0; i < profile->count && i < 1000; ++i) {
            Property property;
            std::memcpy(&property, at, sizeof(property));
            at += sizeof(property);
            if (property.size < 0 || property.size > 1 << 20) {
                break;
            }
            std::u16string text(static_cast<size_t>(property.size) / sizeof(char16_t), u'\0');
            std::memcpy(text.data(), at, text.size() * sizeof(char16_t));
            at += property.size;
            const std::string_view name{property.name, strnlen(property.name, NameLength)};
            const struct {
                const char* name;
                Value* value;
                bool percent;
            } wanted[]{
                {"Dlg_PFEnable", &state.anti_lag, false},
                {"Chil_PFEnable", &state.chill, false},
                {"Chil_MinFRate", &state.chill_low, false},
                {"Chil_MaxFRate", &state.chill_high, false},
                {"TurboSync", &state.enhanced_sync, false},
                {"VSyncControl", &state.vertical_refresh, false},
                {"Ris_PFEnable", &state.sharpening, false},
                {"Ris_SHDegree", &state.sharpening_percent, true},
                {"Vsr_PFEnable", &state.super_resolution, false},
                {"FRAMEGEN_PFEnable", &state.fluid_motion, false},
                {"ShaderCache", &state.shader_cache, false},
            };
            for (const auto& one : wanted) {
                if (name == one.name) {
                    one.value->own = OwnValue(text, one.percent);
                }
            }
        }
    }
    if (loaded) {
        unload(context);
    }
    destroy(context);
    for (void* const memory : allocations) {
        std::free(memory);
    }
    allocations.clear();
    return true;
}

State ReadAll(const std::wstring& program, const std::string& gpu_name) {
    State state;
    state.read = ReadEverywhere(state, gpu_name);
    if (state.read) {
        state.shader_cache.everywhere = ShaderCacheEverywhere(gpu_name);
        ReadOwn(state, program);
    }
    return state;
}

struct Question {
    std::wstring program;
    std::string gpu_name;
    std::promise<State> answer;
};

void Answer(Question& question) {
    question.answer.set_value(ReadAll(question.program, question.gpu_name));
}

/// A crash in the driver's library ends this question, not Ember.
bool Guarded(Question& question) {
    __try {
        Answer(question);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

} // Anonymous namespace

State Read(const std::wstring& program, const std::string& gpu_name) {
    static std::atomic<bool> gave_up{}; // one hung or crashed question is enough for a session
    if (gave_up.load()) {
        return {};
    }
    auto question = std::make_shared<Question>(program, gpu_name);
    auto answer = question->answer.get_future();
    std::thread([question] {
        if (!Guarded(*question)) {
            gave_up = true;
            try {
                question->answer.set_value({});
            } catch (const std::future_error&) {
            }
        }
    }).detach();
    if (answer.wait_for(std::chrono::seconds{3}) != std::future_status::ready) {
        gave_up = true;
        LOG_WARNING(Frontend, "AMD Software's settings: the driver did not answer");
        return {};
    }
    const State state = answer.get();
    const auto say = [](const Value& value) {
        return (value.everywhere ? std::to_string(*value.everywhere) : std::string{"?"}) +
               (value.own ? "/" + std::to_string(*value.own) : std::string{});
    };
    LOG_INFO(Frontend,
             "AMD Software's settings (all programs/Ember's own): read {}, own entry {}, anti-lag "
             "{}, chill {} {}-{}, enhanced sync {}, vertical refresh {}, limit {}, sharpening {} "
             "at {}, super resolution {}, fluid motion {}, shader cache {}",
             state.read, state.own_entry, say(state.anti_lag), say(state.chill),
             say(state.chill_low), say(state.chill_high), say(state.enhanced_sync),
             say(state.vertical_refresh), say(state.frame_limit), say(state.sharpening),
             say(state.sharpening_percent), say(state.super_resolution), say(state.fluid_motion),
             say(state.shader_cache));
    return state;
}

bool OpenSoftware() {
    wchar_t folder[MAX_PATH]{};
    DWORD size = sizeof(folder) - sizeof(wchar_t);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\AMD\\CN", L"InstallDir", RRF_RT_REG_SZ, nullptr,
                     folder, &size) != ERROR_SUCCESS) {
        return false;
    }
    std::wstring path{folder};
    if (!path.empty() && path.back() != L'\\') {
        path += L'\\';
    }
    path += L"RadeonSoftware.exe";
    return reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr,
                                                   SW_SHOWNORMAL)) > 32;
}

} // namespace Ember::Adrenalin

#else

namespace Ember::Adrenalin {

State Read(const std::wstring&, const std::string&) {
    return {};
}

bool OpenSoftware() {
    return false;
}

} // namespace Ember::Adrenalin

#endif

// NarratorSapi.cpp — la voz del narrador con SAPI 5 y la detección de lectores de pantalla (ver Narrator.h).
//
// SAPI y no Windows.Media.SpeechSynthesis: es COM normal, sin C++/WinRT, y reproduce ella misma el sonido. Las voces
// modernas de Windows ("OneCore") están en otra rama del registro que SAPI también sabe leer: se miran las dos.
#include "Narrator.h"

#include <windows.h>

#include <sapi.h>
#include <tlhelp32.h>
#include <wrl/client.h>

#include <algorithm>
#include <cwchar>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "sapi.lib")

namespace Faro::AccessibilityKit
{
    using Microsoft::WRL::ComPtr;

    namespace
    {
        constexpr const wchar_t* VoiceCategories[] = {
            L"HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Speech\\Voices",
            L"HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Speech_OneCore\\Voices",
        };

        // Idioma de una voz: su atributo "Language" es un LANGID en hexadecimal, a veces varios ("C0A;80A").
        [[nodiscard]] WORD GetVoiceLanguage(ISpObjectToken& Token)
        {
            ComPtr<ISpDataKey> Attributes;
            wchar_t* Text = nullptr;
            WORD Result = 0;
            if (SUCCEEDED(Token.OpenKey(L"Attributes", &Attributes)) && SUCCEEDED(Attributes->GetStringValue(L"Language", &Text)))
            {
                Result = PRIMARYLANGID(static_cast<WORD>(std::wcstoul(Text, nullptr, 16)));
                CoTaskMemFree(Text);
            }
            return Result;
        }

        [[nodiscard]] ComPtr<ISpObjectToken> FindVoice(WORD PrimaryLanguage)
        {
            for (const wchar_t* const Path : VoiceCategories)
            {
                ComPtr<ISpObjectTokenCategory> Category;
                ComPtr<IEnumSpObjectTokens> Voices;
                if (FAILED(CoCreateInstance(CLSID_SpObjectTokenCategory, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&Category))) ||
                    FAILED(Category->SetId(Path, FALSE)) || FAILED(Category->EnumTokens(nullptr, nullptr, &Voices)))
                {
                    continue;
                }
                ComPtr<ISpObjectToken> Token;
                while (Voices->Next(1, Token.ReleaseAndGetAddressOf(), nullptr) == S_OK)
                {
                    if (GetVoiceLanguage(*Token.Get()) == PrimaryLanguage)
                    {
                        return Token;
                    }
                }
            }
            return nullptr;
        }

        class FSapiVoice final : public ISpeechVoice
        {
        public:
            explicit FSapiVoice(ComPtr<ISpVoice> InVoice) : Voice(std::move(InVoice)) {}
            ~FSapiVoice() override { Stop(); }

            void Speak(const FString& Text) override
            {
                // SPF_IS_NOT_XML: un «<» en el texto de un juego no es una etiqueta de SAPI.
                Voice->Speak(Text.ToWide().c_str(), SPF_ASYNC | SPF_IS_NOT_XML, nullptr);
            }
            void Stop() override { Voice->Speak(nullptr, SPF_ASYNC | SPF_PURGEBEFORESPEAK, nullptr); }
            bool IsSpeaking() override
            {
                // Se pregunta por el final y no por el estado: justo después de Speak el estado aún dice que no habla.
                return Voice->WaitUntilDone(0) == S_FALSE;
            }
            void SetRate(int32 Percent) override { Voice->SetRate((std::clamp(Percent, 0, 100) - 50) / 5); } // SAPI: de -10 a 10
            void SetVolume(int32 Percent) override { Voice->SetVolume(static_cast<USHORT>(std::clamp(Percent, 0, 100))); }

        private:
            ComPtr<ISpVoice> Voice;
        };
    }

    std::unique_ptr<ISpeechVoice> MakeSapiVoice(const FString& Language)
    {
        ComPtr<ISpVoice> Voice;
        if (FAILED(CoCreateInstance(CLSID_SpVoice, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&Voice))))
        {
            return nullptr;
        }
        const WORD Wanted = PRIMARYLANGID(LANGIDFROMLCID(LocaleNameToLCID(Language.ToWide().c_str(), LOCALE_ALLOW_NEUTRAL_NAMES)));
        if (const ComPtr<ISpObjectToken> Token = FindVoice(Wanted))
        {
            Voice->SetVoice(Token.Get()); // si falla, sigue con la predeterminada
        }
        // Una frase vacía descubre ahora, y no en mitad del juego, si no hay voces o no hay salida de sonido.
        if (FAILED(Voice->Speak(L"", SPF_ASYNC | SPF_IS_NOT_XML, nullptr)))
        {
            return nullptr;
        }
        return std::make_unique<FSapiVoice>(std::move(Voice));
    }

    bool IsScreenReaderRunning()
    {
        BOOL bRunning = FALSE;
        if (SystemParametersInfoW(SPI_GETSCREENREADER, 0, &bRunning, 0) != FALSE && bRunning != FALSE)
        {
            return true;
        }
        // El Narrador de Windows no activa ese aviso (lo dice la documentación de SPI_GETSCREENREADER).
        DWORD OurSession = 0;
        ProcessIdToSessionId(GetCurrentProcessId(), &OurSession);
        const HANDLE Snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (Snapshot == INVALID_HANDLE_VALUE)
        {
            return false;
        }
        bool bFound = false;
        PROCESSENTRY32W Entry = {};
        Entry.dwSize = sizeof(Entry);
        for (BOOL bMore = Process32FirstW(Snapshot, &Entry); bMore != FALSE && !bFound; bMore = Process32NextW(Snapshot, &Entry))
        {
            DWORD Session = 0;
            bFound = lstrcmpiW(Entry.szExeFile, L"Narrator.exe") == 0 && ProcessIdToSessionId(Entry.th32ProcessID, &Session) != FALSE &&
                     Session == OurSession; // el de otro usuario no se oye aquí
        }
        CloseHandle(Snapshot);
        return bFound;
    }
}

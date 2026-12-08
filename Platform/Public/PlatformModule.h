// PlatformModule.h — identidad del módulo Platform.
//
// Platform agrupa: ventanas, entrada (XInput), tiempo, archivos y demás servicios del sistema operativo.
// En la etapa 00 el módulo está vacío: esta función existe solo para que la biblioteca
// tenga al menos un símbolo (una .lib sin símbolos provoca el aviso LNK4221, que con
// "avisos como errores" rompería la compilación) y para poder comprobar desde las pruebas
// que el módulo se enlaza correctamente.
#pragma once

namespace Faro::Platform
{
    // Devuelve el nombre del módulo, legible en voz alta (útil en registros y diagnósticos).
    [[nodiscard]] const char* GetModuleName() noexcept;
}

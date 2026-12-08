// PhysicsModule.h — identidad del módulo Physics.
//
// Physics agrupa: colisiones y simulación física.
// En la etapa 00 el módulo está vacío: esta función existe solo para que la biblioteca
// tenga al menos un símbolo (una .lib sin símbolos provoca el aviso LNK4221, que con
// "avisos como errores" rompería la compilación) y para poder comprobar desde las pruebas
// que el módulo se enlaza correctamente.
#pragma once

namespace Faro::Physics
{
    // Devuelve el nombre del módulo, legible en voz alta (útil en registros y diagnósticos).
    [[nodiscard]] const char* GetModuleName() noexcept;
}

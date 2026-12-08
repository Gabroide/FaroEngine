# Convenciones de código

- Prefijos: `A` actores, `U` objetos reflejados, `F` structs de valor, `E` enums, `I` interfaces, `T` plantillas.
- Tipos: `int32`, `uint64`, `float`, `FString`, `FName`, `FText`. Coordenadas: Z arriba, centímetros, grados.
- Archivos: `Modulo/Public/*.h` (API), `Modulo/Private/*.cpp`. Un tipo principal por archivo.
- Errores: `check()` para invariantes, `ensure()` para recuperables, sin excepciones en el motor.
- Comentarios en español, explicando el porqué. Textos visibles siempre vía `FText` (localizables).
- Todo texto visible o anunciado debe poder leerse en voz alta: sin símbolos ni códigos sin explicar.

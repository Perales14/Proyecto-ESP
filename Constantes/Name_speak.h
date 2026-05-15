// Definición del catálogo de audios estáticos
namespace ArchivoAudio {
    // 1. Saludos y Presencia [cite: 30, 31, 32]
    constexpr const char* SALUDO_AM   = "saludo_am.mp3";
    constexpr const char* SALUDO_CAS  = "saludo_cas.mp3";

    // 2. Reposo
    constexpr const char* REP_INICIO  = "rep_inicio.mp3";

    // 2. Productividad y Tiempo [cite: 14, 15, 16, 20, 24]
    constexpr const char* POM_INICIO  = "pom_inicio.mp3";
    constexpr const char* POM_FIN     = "pom_fin.mp3";
    constexpr const char* ALARMA_BASE = "alarma_base.mp3";
    constexpr const char* ALARMA_FIN = "alarma_fin.mp3";

    // 3. Reacciones Ambientales [cite: 36, 37, 39, 40]
    constexpr const char* CLIMA_CAL   = "clima_cal.mp3";
    constexpr const char* CLIMA_FRIO  = "clima_frio.mp3";

    // 4. Reacciones Físicas [cite: 41, 42, 47, 48]
    constexpr const char* PROT_MAREO  = "prot_mareo.mp3";
    constexpr const char* PROT_GOLPE  = "prot_golpe.mp3";

    // 5. Utilidades del Sistema [cite: 62, 63, 69]
    constexpr const char* SYS_FOTO    = "sys_foto.mp3";
    constexpr const char* SYS_LISTEN  = "sys_listen.mp3";
    
    // NOTA: Para el TTS (texto a voz generado por IA), 
    // no usaremos una constante, sino que pasaremos la URL dinámica.
}
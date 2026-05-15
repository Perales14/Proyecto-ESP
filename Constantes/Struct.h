// Estructura global para el estado físico de BMO
struct TelemetriaBMO {
    // 1. Sensores de lectura periódica (Se leen cada X segundos)
    float temperatura;
    float humedad;
    uint8_t hora;
    uint8_t minuto;
    uint8_t UltimaActividad; //para reposo

    // 2. Sensores por Interrupción (Se actualizan instantáneamente por hardware)
    // Se usa 'volatile' porque cambian fuera del flujo normal del programa
    volatile bool movimientoDetectado; // Cambia a true si el PIR detecta algo
    volatile bool maltratoDetectado;   // Cambia a true si el MPU6050 detecta un golpe/giro

    // 3. Variables de estado lógicas
    bool modoPomodoroActivo;
};

// Instancia global que consultarán todas tus funciones

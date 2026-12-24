// The texts RustDesk does not have, by their English words.
#include <string>
#include <unordered_map>

namespace core {
const std::string *ownText(const std::string &key, bool spanish) {
  static const std::unordered_map<std::string, std::string> es = {
      {"WOL", "Encender por la red (WOL)"},
      {"Could not reconnect to the ID server. Retry or use a relay from the start.",
       "No se pudo volver a contactar al servidor de ID. Puedes reintentar o usar el relay desde el inicio."},
      {"Select a session", "Elige una sesión"},
      {"End voice call", "Terminar la llamada"},
      {"Invalid value", "Valor no válido"},
      {"Token", "Token"},
      {"Copy", "Copiar"},
      {"Scan QR code", "Escanear un código QR"},
      {"Scan QR", "Escanear QR"},
      {"No QR code found", "No se encontró ningún código QR"},
      {"Invalid QR code", "El código QR no es válido"},
      {"No camera was found. You can choose a picture of the code instead.", "No se encontró ninguna cámara. Puedes elegir una imagen del código."},
      {"Choose a picture", "Elegir una imagen"},
      {"Flashlight", "Linterna"},
      {"Switch camera", "Cambiar de cámara"},
      {"token is required!", "¡Hace falta el token!"},
      {"Waiting account auth", "Entra con tu cuenta en el navegador y vuelve aquí"},
      {"Login account auth", "Entrando…"},
      {"Loading...", "Cargando…"},
      {"Legacy address book", "Directorio anterior"},
      {"Up to 300 letters", "Hasta 300 letras"},
      {"Failed to open terminal", "No se pudo abrir la terminal"},
      {"Terminal exited", "La terminal terminó"},
  };
  if (!spanish) return nullptr;
  auto found = es.find(key);
  return found == es.end() ? nullptr : &found->second;
}
}  // namespace core

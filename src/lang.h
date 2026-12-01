/*
 * User interface translations (menu F1 and setup). UTF-8 strings; the menu font covers the accented letters
 * of Italian, Portuguese and Spanish. Default language = Windows UI language, changeable from the menu.
 * To add a language: add a column to every entry and a name in g_lang_names.
 */
enum { L_IT, L_EN, L_PT, L_ES, L_COUNT };
static const char *g_lang_names[L_COUNT] = { "Italiano", "English", "Portugu\xc3\xaas", "Espa\xc3\xb1ol" };
static const char *g_lang_codes[L_COUNT] = { "it", "en", "pt", "es" };
static int g_lang = L_EN;

enum {
    S_MENU_TITLE, S_HDR_VIDEO, S_HDR_ARTWORK, S_HDR_AUDIO, S_HDR_GAME, S_HDR_PAD1, S_HDR_PAD2,
    S_SCREEN, S_ASPECT, S_FILTER, S_SCAN, S_CURVE, S_MASK, S_BLOOM, S_VIGNETTE,
    S_ART_IMAGE, S_ART_FIT, S_GAME_SIZE, S_ART_OPEN,
    S_MUSIC_VOL, S_SFX_VOL, S_FRAMELIMIT, S_LANGUAGE, S_AKUMA, S_O_AKUMA_CODE, S_O_AKUMA_EASY,
    S_SUPER, S_O_SUPER_EASY, S_PANELS, S_O_PLAYER1, S_O_PLAYER2,
    S_PAN_SPECIALS, S_PAN_TIPS, S_PAN_LEGEND, S_PAN_SUPERVER,
    S_HIT_LP, S_HIT_MP, S_HIT_HP, S_HIT_LK, S_HIT_MK, S_HIT_HK,
    S_PAD_RESET, S_CLOSE, S_QUIT,
    S_O_WINDOW, S_O_FULLSCREEN, S_O_43, S_O_43INT, S_O_STRETCH,
    S_O_SHARP, S_O_SOFT, S_O_SCANLINES, S_O_CRT, S_O_NO, S_O_YES,
    S_O_ART_FILL, S_O_ART_FIT, S_O_NONE,
    S_PRESS_BUTTON, S_PRESS_BUTTON_MSG, S_MENU_HELP,
    S_ERR_VERSION,
    S_SETUP_TITLE, S_SETUP_WELCOME, S_SETUP_PICK, S_SETUP_FILTER_IMG, S_SETUP_FILTER_ALL,
    S_SETUP_ASK_FOLDER, S_SETUP_PICK_FOLDER, S_SETUP_ASK_AUDIO,
    S_SETUP_STEP_READ, S_SETUP_STEP_EXTRACT, S_SETUP_STEP_AUDIO, S_SETUP_STEP_COPY, S_SETUP_STEP_PATCH,
    S_SETUP_DONE, S_SETUP_DONE_NOAUDIO, S_SETUP_FAILED,
    S_E_OPEN, S_E_FORMAT, S_E_NODATA, S_E_NOGAME, S_E_WRITE, S_E_ISO,
    S_COUNT
};

static const char *g_str[S_COUNT][L_COUNT] = {
    [S_MENU_TITLE] = { "IMPOSTAZIONI", "SETTINGS", "CONFIGURA\xc3\x87\xc3\x95" "ES", "AJUSTES" },
    [S_HDR_VIDEO] = { "VIDEO", "VIDEO", "V\xc3\x8d" "DEO", "V\xc3\x8d" "DEO" },
    [S_HDR_ARTWORK] = { "ARTWORK (cartella artwork)", "ARTWORK (artwork folder)", "ARTE (pasta artwork)", "ILUSTRACIONES (carpeta artwork)" },
    [S_HDR_AUDIO] = { "AUDIO", "AUDIO", "\xc3\x81UDIO", "AUDIO" },
    [S_HDR_GAME] = { "GIOCO", "GAME", "JOGO", "JUEGO" },
    [S_HDR_PAD1] = { "PAD GIOCATORE 1", "PLAYER 1 GAMEPAD", "CONTROLE JOGADOR 1", "MANDO JUGADOR 1" },
    [S_HDR_PAD2] = { "PAD GIOCATORE 2", "PLAYER 2 GAMEPAD", "CONTROLE JOGADOR 2", "MANDO JUGADOR 2" },
    [S_SCREEN] = { "Schermo", "Display", "Tela", "Pantalla" },
    [S_ASPECT] = { "Proporzioni", "Aspect ratio", "Propor\xc3\xa7\xc3\xa3o", "Proporci\xc3\xb3n" },
    [S_FILTER] = { "Filtro", "Filter", "Filtro", "Filtro" },
    [S_SCAN] = { "Intensit\xc3\xa0 scanline", "Scanline strength", "Intensidade das scanlines", "Intensidad de scanlines" },
    [S_CURVE] = { "Curvatura (CRT)", "Curvature (CRT)", "Curvatura (CRT)", "Curvatura (CRT)" },
    [S_MASK] = { "Maschera fosfori (CRT)", "Phosphor mask (CRT)", "M\xc3\xa1scara de f\xc3\xb3sforo (CRT)", "M\xc3\xa1scara de f\xc3\xb3sforo (CRT)" },
    [S_BLOOM] = { "Bagliore (CRT)", "Glow (CRT)", "Brilho (CRT)", "Resplandor (CRT)" },
    [S_VIGNETTE] = { "Vignettatura (CRT)", "Vignette (CRT)", "Vinheta (CRT)", "Vi\xc3\xb1" "eta (CRT)" },
    [S_ART_IMAGE] = { "Immagine", "Image", "Imagem", "Imagen" },
    [S_ART_FIT] = { "Adattamento", "Fit", "Ajuste", "Ajuste" },
    [S_GAME_SIZE] = { "Dimensione gioco", "Game size", "Tamanho do jogo", "Tama\xc3\xb1o del juego" },
    [S_ART_OPEN] = { "Apri la cartella artwork", "Open the artwork folder", "Abrir a pasta artwork", "Abrir la carpeta artwork" },
    [S_MUSIC_VOL] = { "Volume musica", "Music volume", "Volume da m\xc3\xbasica", "Volumen de la m\xc3\xbasica" },
    [S_SFX_VOL] = { "Volume effetti", "Effects volume", "Volume dos efeitos", "Volumen de efectos" },
    [S_FRAMELIMIT] = { "Limitatore di frame", "Frame limiter", "Limitador de quadros", "Limitador de fotogramas" },
    [S_LANGUAGE] = { "Lingua", "Language", "Idioma", "Idioma" },
    [S_AKUMA] = { "Akuma", "Akuma", "Akuma", "Akuma" },
    [S_O_AKUMA_CODE] = { "Codice originale", "Original code", "C\xc3\xb3""digo original", "C\xc3\xb3""digo original" },
    [S_O_AKUMA_EASY] = { "Back/Tab + pugno debole", "Back/Tab + Jab", "Back/Tab + soco fraco", "Back/Tab + pu\xc3\xb1o d\xc3\xa9""bil" },
    [S_SUPER] = { "Personaggi Super", "Super characters", "Personagens Super", "Personajes Super" },
    [S_O_SUPER_EASY] = { "Tieni Start/Backspace", "Hold Start/Backspace", "Segurar Start/Backspace", "Mantener Start/Retroceso" },
    [S_PANELS] = { "Pannelli mosse", "Move list panels", "Pain\xc3\xa9is de golpes", "Paneles de golpes" },
    [S_O_PLAYER1] = { "Giocatore 1", "Player 1", "Jogador 1", "Jugador 1" },
    [S_O_PLAYER2] = { "Giocatore 2", "Player 2", "Jogador 2", "Jugador 2" },
    [S_PAN_SPECIALS] = { "MOSSE SPECIALI", "SPECIAL MOVES", "GOLPES ESPECIAIS", "MOVIMIENTOS ESPECIALES" },
    [S_PAN_TIPS] = { "CONSIGLI", "TIPS & TRICKS", "DICAS", "CONSEJOS" },
    [S_PAN_LEGEND] = { "[\xe2\x86\x90] = tieni premuto 2 secondi (carica). P = pugno, K = calcio. Le mosse a 3 pugni o 3 calci vogliono solo medio + forte.",
                       "[\xe2\x86\x90] = hold 2 seconds (charge). P = punch, K = kick. Moves with 3 punches or 3 kicks only need medium + heavy.",
                       "[\xe2\x86\x90] = segure 2 segundos (carga). P = soco, K = chute. Golpes com 3 socos ou 3 chutes s\xc3\xb3 pedem m\xc3\xa9" "dio + forte.",
                       "[\xe2\x86\x90] = mant\xc3\xa9n 2 segundos (carga). P = pu\xc3\xb1" "etazo, K = patada. Los golpes de 3 pu\xc3\xb1" "etazos o 3 patadas solo piden medio + fuerte." },
    [S_PAN_SUPERVER] = { "Versione Super (SSF2): niente Super Combo, alcune mosse sono diverse.", "Super version (SSF2): no Super Combo, some moves are different.",
                         "Vers\xc3\xa3o Super (SSF2): sem Super Combo, alguns golpes s\xc3\xa3o diferentes.", "Versi\xc3\xb3n Super (SSF2): sin Super Combo, algunos golpes son distintos." },
    [S_HIT_LP] = { "Pugno debole", "Light punch", "Soco fraco", "Pu\xc3\xb1" "etazo d\xc3\xa9" "bil" },
    [S_HIT_MP] = { "Pugno medio", "Medium punch", "Soco m\xc3\xa9" "dio", "Pu\xc3\xb1" "etazo medio" },
    [S_HIT_HP] = { "Pugno forte", "Heavy punch", "Soco forte", "Pu\xc3\xb1" "etazo fuerte" },
    [S_HIT_LK] = { "Calcio debole", "Light kick", "Chute fraco", "Patada d\xc3\xa9" "bil" },
    [S_HIT_MK] = { "Calcio medio", "Medium kick", "Chute m\xc3\xa9" "dio", "Patada media" },
    [S_HIT_HK] = { "Calcio forte", "Heavy kick", "Chute forte", "Patada fuerte" },
    [S_PAD_RESET] = { "Ripristina pulsanti predefiniti", "Restore default buttons", "Restaurar bot\xc3\xb5" "es padr\xc3\xa3o", "Restablecer botones" },
    [S_CLOSE] = { "Chiudi (F1)", "Close (F1)", "Fechar (F1)", "Cerrar (F1)" },
    [S_QUIT] = { "Esci dal gioco", "Quit game", "Sair do jogo", "Salir del juego" },
    [S_O_WINDOW] = { "Finestra", "Window", "Janela", "Ventana" },
    [S_O_FULLSCREEN] = { "Schermo intero", "Fullscreen", "Tela cheia", "Pantalla completa" },
    [S_O_43] = { "4:3", "4:3", "4:3", "4:3" },
    [S_O_43INT] = { "4:3 multipli interi", "4:3 integer scale", "4:3 escala inteira", "4:3 escala entera" },
    [S_O_STRETCH] = { "Adatta allo schermo", "Stretch to screen", "Esticar na tela", "Ajustar a la pantalla" },
    [S_O_SHARP] = { "Nitido", "Sharp", "N\xc3\xadtido", "N\xc3\xadtido" },
    [S_O_SOFT] = { "Morbido", "Smooth", "Suave", "Suave" },
    [S_O_SCANLINES] = { "Scanline", "Scanlines", "Scanlines", "Scanlines" },
    [S_O_CRT] = { "CRT", "CRT", "CRT", "CRT" },
    [S_O_NO] = { "No", "No", "N\xc3\xa3o", "No" },
    [S_O_YES] = { "S\xc3\xac", "Yes", "Sim", "S\xc3\xad" },
    [S_O_ART_FILL] = { "Riempi lo schermo", "Fill the screen", "Preencher a tela", "Llenar la pantalla" },
    [S_O_ART_FIT] = { "Intera (bande nere)", "Whole (black bars)", "Inteira (barras pretas)", "Completa (bandas negras)" },
    [S_O_NONE] = { "Nessuna", "None", "Nenhuma", "Ninguna" },
    [S_PRESS_BUTTON] = { "premi un pulsante...", "press a button...", "aperte um bot\xc3\xa3o...", "pulsa un bot\xc3\xb3n..." },
    [S_PRESS_BUTTON_MSG] = { "Premi il pulsante sul pad del giocatore %d (Esc annulla)", "Press the button on player %d's gamepad (Esc cancels)",
                             "Aperte o bot\xc3\xa3o no controle do jogador %d (Esc cancela)", "Pulsa el bot\xc3\xb3n en el mando del jugador %d (Esc cancela)" },
    [S_MENU_HELP] = { "Su/Gi\xc3\xb9 scegli  Sx/Dx cambia  Invio/A conferma  F1/Esc/B chiudi",
                      "Up/Down select  Left/Right change  Enter/A confirm  F1/Esc/B close",
                      "Cima/Baixo escolhe  Esq/Dir muda  Enter/A confirma  F1/Esc/B fecha",
                      "Arriba/Abajo elige  Izq/Der cambia  Intro/A confirma  F1/Esc/B cierra" },
    [S_ERR_VERSION] = {
        "Questa versione di SF2TURBO.EXE non \xc3\xa8 supportata (%ld byte, CRC32 %08X).\nVersioni supportate: CD originale 1.0 e patch 1.5.",
        "This SF2TURBO.EXE build is not supported (%ld bytes, CRC32 %08X).\nSupported: original CD 1.0 and patch 1.5.",
        "Esta vers\xc3\xa3o do SF2TURBO.EXE n\xc3\xa3o \xc3\xa9 suportada (%ld bytes, CRC32 %08X).\nSuportadas: CD original 1.0 e patch 1.5.",
        "Esta versi\xc3\xb3n de SF2TURBO.EXE no es compatible (%ld bytes, CRC32 %08X).\nCompatibles: CD original 1.0 y parche 1.5." },
    [S_SETUP_TITLE] = { "SSF2T - Installazione", "SSF2T - Setup", "SSF2T - Instala\xc3\xa7\xc3\xa3o", "SSF2T - Instalaci\xc3\xb3n" },
    [S_SETUP_WELCOME] = {
        "Per giocare serve il tuo CD originale di Super Street Fighter II Turbo (PC, GameTek 1995).\n\n"
        "Scegli l'immagine del disco (.cue, .mds, .ccd, .nrg, .iso...). Il gioco verr\xc3\xa0 preparato nella cartella del loader.\n\n"
        "Se invece hai gi\xc3\xa0 una cartella con il gioco installato (anche con la patch 1.5), premi Annulla nella finestra seguente.",
        "You need your original Super Street Fighter II Turbo CD (PC, GameTek 1995).\n\n"
        "Choose the disc image (.cue, .mds, .ccd, .nrg, .iso...). The game will be prepared inside the loader folder.\n\n"
        "If you already have a folder with the game installed (also with patch 1.5), press Cancel in the next window.",
        "\xc3\x89 necess\xc3\xa1rio o seu CD original de Super Street Fighter II Turbo (PC, GameTek 1995).\n\n"
        "Escolha a imagem do disco (.cue, .mds, .ccd, .nrg, .iso...). O jogo ser\xc3\xa1 preparado na pasta do loader.\n\n"
        "Se voc\xc3\xaa j\xc3\xa1 tem uma pasta com o jogo instalado (tamb\xc3\xa9m com o patch 1.5), pressione Cancelar na pr\xc3\xb3xima janela.",
        "Necesitas tu CD original de Super Street Fighter II Turbo (PC, GameTek 1995).\n\n"
        "Elige la imagen del disco (.cue, .mds, .ccd, .nrg, .iso...). El juego se preparar\xc3\xa1 en la carpeta del loader.\n\n"
        "Si ya tienes una carpeta con el juego instalado (tambi\xc3\xa9n con el parche 1.5), pulsa Cancelar en la siguiente ventana." },
    [S_SETUP_PICK] = { "Scegli l'immagine del CD", "Choose the CD image", "Escolha a imagem do CD", "Elige la imagen del CD" },
    [S_SETUP_FILTER_IMG] = { "Immagini disco", "Disc images", "Imagens de disco", "Im\xc3\xa1genes de disco" },
    [S_SETUP_FILTER_ALL] = { "Tutti i file", "All files", "Todos os arquivos", "Todos los archivos" },
    [S_SETUP_ASK_FOLDER] = { "Vuoi usare una cartella con il gioco gi\xc3\xa0 installato?", "Do you want to use a folder with the game already installed?",
                             "Quer usar uma pasta com o jogo j\xc3\xa1 instalado?", "\xc2\xbfQuieres usar una carpeta con el juego ya instalado?" },
    [S_SETUP_PICK_FOLDER] = { "Scegli la cartella che contiene SF2TURBO.EXE", "Choose the folder that contains SF2TURBO.EXE",
                              "Escolha a pasta que cont\xc3\xa9m SF2TURBO.EXE", "Elige la carpeta que contiene SF2TURBO.EXE" },
    [S_SETUP_ASK_AUDIO] = { "La musica del gioco \xc3\xa8 sul CD. Vuoi scegliere anche l'immagine del CD per avere la musica?",
                            "The game music is on the CD. Do you also want to choose the CD image to get the music?",
                            "A m\xc3\xbasica do jogo est\xc3\xa1 no CD. Quer escolher tamb\xc3\xa9m a imagem do CD para ter a m\xc3\xbasica?",
                            "La m\xc3\xbasica del juego est\xc3\xa1 en el CD. \xc2\xbfQuieres elegir tambi\xc3\xa9n la imagen del CD para tener la m\xc3\xbasica?" },
    [S_SETUP_STEP_READ] = { "Lettura dell'immagine del disco...", "Reading the disc image...", "Lendo a imagem do disco...", "Leyendo la imagen del disco..." },
    [S_SETUP_STEP_EXTRACT] = { "Estrazione dei file del gioco: %d di %d", "Extracting game files: %d of %d", "Extraindo arquivos do jogo: %d de %d", "Extrayendo archivos del juego: %d de %d" },
    [S_SETUP_STEP_AUDIO] = { "Preparazione delle tracce audio: %d di %d", "Preparing audio tracks: %d of %d", "Preparando faixas de \xc3\xa1udio: %d de %d", "Preparando pistas de audio: %d de %d" },
    [S_SETUP_STEP_COPY] = { "Copia dei file del gioco: %d", "Copying game files: %d", "Copiando arquivos do jogo: %d", "Copiando archivos del juego: %d" },
    [S_SETUP_STEP_PATCH] = { "Applicazione delle patch ufficiali (cartella patches)...", "Applying the official patches (patches folder)...", "Aplicando os patches oficiais (pasta patches)...", "Aplicando los parches oficiales (carpeta patches)..." },
    [S_SETUP_DONE] = { "Installazione completata (%s). Buon divertimento!", "Setup complete (%s). Have fun!", "Instala\xc3\xa7\xc3\xa3o conclu\xc3\xad" "da (%s). Divirta-se!", "Instalaci\xc3\xb3n completada (%s). \xc2\xa1" "Divi\xc3\xa9rtete!" },
    [S_SETUP_DONE_NOAUDIO] = { "Installazione completata (%s), ma senza musica: nessuna traccia audio trovata.",
                               "Setup complete (%s), but without music: no audio tracks found.",
                               "Instala\xc3\xa7\xc3\xa3o conclu\xc3\xad" "da (%s), mas sem m\xc3\xbasica: nenhuma faixa de \xc3\xa1udio encontrada.",
                               "Instalaci\xc3\xb3n completada (%s), pero sin m\xc3\xbasica: no se encontraron pistas de audio." },
    [S_SETUP_FAILED] = { "Installazione non riuscita:\n%s", "Setup failed:\n%s", "A instala\xc3\xa7\xc3\xa3o falhou:\n%s", "La instalaci\xc3\xb3n fall\xc3\xb3:\n%s" },
    [S_E_OPEN] = { "impossibile aprire %s", "cannot open %s", "n\xc3\xa3o foi poss\xc3\xad" "vel abrir %s", "no se puede abrir %s" },
    [S_E_FORMAT] = { "formato dell'immagine non riconosciuto: %s", "unrecognised image format: %s", "formato de imagem n\xc3\xa3o reconhecido: %s", "formato de imagen no reconocido: %s" },
    [S_E_NODATA] = { "l'immagine non contiene una traccia dati", "the image has no data track", "a imagem n\xc3\xa3o tem faixa de dados", "la imagen no tiene pista de datos" },
    [S_E_NOGAME] = { "questo non sembra il CD di Super Street Fighter II Turbo (manca %s)", "this does not look like the Super Street Fighter II Turbo CD (%s missing)",
                     "isto n\xc3\xa3o parece o CD de Super Street Fighter II Turbo (falta %s)", "esto no parece el CD de Super Street Fighter II Turbo (falta %s)" },
    [S_E_WRITE] = { "impossibile scrivere %s", "cannot write %s", "n\xc3\xa3o foi poss\xc3\xad" "vel gravar %s", "no se puede escribir %s" },
    [S_E_ISO] = { "file system ISO9660 non valido", "invalid ISO9660 file system", "sistema de arquivos ISO9660 inv\xc3\xa1lido", "sistema de archivos ISO9660 no v\xc3\xa1lido" },
};

static const char *T(int id) { const char *s = g_str[id][g_lang]; return s ? s : g_str[id][L_EN]; }

#ifdef _WIN32
/* UTF-8 -> UTF-16 for MessageBox/dialogs */
static WCHAR *W(const char *s)
{
    static WCHAR buf[4][2048]; static int k;
    WCHAR *b = buf[k++ & 3];
    MultiByteToWideChar(CP_UTF8, 0, s, -1, b, 2048);
    return b;
}
#endif

static void lang_init(void)
{
    char ini[MAX_PATH], code[16] = "";
    GetModuleFileNameA(NULL, ini, MAX_PATH);
    char *sl = strrchr(ini, '\\'); if (sl) strcpy(sl + 1, "ssf2t.ini");
    GetPrivateProfileStringA("ssf2t", "language", "", code, sizeof code, ini);
    for (int i = 0; i < L_COUNT; i++) if (!_stricmp(code, g_lang_codes[i])) { g_lang = i; return; }
#ifdef _WIN32
    switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {
    case LANG_ITALIAN: g_lang = L_IT; break;
    case LANG_PORTUGUESE: g_lang = L_PT; break;
    case LANG_SPANISH: g_lang = L_ES; break;
    default: g_lang = L_EN;
    }
#else   /* Linux: LC_ALL / LC_MESSAGES / LANG, e.g. "it_IT.UTF-8" */
    const char *e = getenv("LC_ALL"); if (!e || !*e) e = getenv("LC_MESSAGES"); if (!e || !*e) e = getenv("LANG");
    g_lang = L_EN;
    for (int i = 0; e && i < L_COUNT; i++) if (!_strnicmp(e, g_lang_codes[i], 2)) g_lang = i;
#endif
}

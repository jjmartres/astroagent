"""The usage section: an example Claude Code session, rendered like the terminal UI.

The session skeleton (tool calls and their outputs) is shared by every language; only what the user types,
what the agent says and its thinking are translated. Numbers are illustrative but consistent:
1,000 subs (800 D1 + 200 D2, 180 s), 962 kept by Frame Analysis, 4 more rejected by the user = 958
(768 D1 = 38.4 h, 190 D2 = 9.5 h).
"""

NB = "pixinsight - run_pjsr (MCP)"  # Nebulis, through the Nebulis Connector's script API inside PixInsight
AP = "python3 ~/.claude/skills/astro-project/scripts/astro_project.py"

# (kind, payload). Kinds: user, think, skill, tool, say, note. Strings in {braces} are translated keys.
SESSION = [
    ("user", "{u1}"),
    ("skill", ("astro-processing", ["Successfully loaded skill"])),
    ("think", "{t1}"),
    ("tool", (f"{NB}(include: [\"…/Nebulis/NebulisCore.js\", \"…/nebulis-io.js\"], code: \"NebulisAPI.sessions('Sh2-105') … NebulisAPI.snr('Sh2-105')\")", [
        "2026-09-05  D1 (180s)  120 subs",
        "2026-09-06  D1 (180s)  120 subs",
        "… +9 lines (ctrl+o to expand)"])),
    ("say", "{a1}"),
    ("user", "{u2}"),
    ("tool", (f"{NB}(code: \"nebulisAnalysisSummary('Sh2-105', …)\", async: true)", [
        "2026-09-08 · measured 120/120 · kept 120 · grades: good 116, fair 4 · flags: soft 4",
        "typical frame: stars 812 · FWHM 2.6 px · elongation 1.08",
        "… +8 lines (ctrl+o to expand)"])),
    ("say", "{a2}"),
    ("user", "{u3}"),
    ("tool", (f"{NB}(code: \"NebulisAPI.review('Sh2-105', [{{ frame: '…/Light_Sh2-105_180.0s_D1_0041.fit', keep: false }}, …])\")", [
        "{\"updated\": 4, \"unmatched\": 0}"])),
    ("tool", (f"{NB}(code: \"NebulisAPI.plan('Sh2-105') …\")", [
        "lights 958 kept, 42 not kept · errors 0 · warnings 1",
        "warning: flat_other_night {\"bundle\": \"Flat_D2_0.42s\", \"days\": 3}",
        "… +38 lines (ctrl+o to expand)"])),
    ("think", "{t2}"),
    ("say", "{a3}"),
    ("user", "{u4}"),
    ("tool", (f"{NB}(code: \"NebulisAPI.download('Sh2-105', nebulisHooks({{ dest: '~/Astro/Processing/Sh2-105/data/Sh2-105' }}))\", async: true)", [
        "job started"])),
    ("tool", ("pixinsight - job_status (MCP)", [
        "done · lights 958 downloaded, 0 failed · calibration 4 sets · manifest.json written"])),
    ("tool", (f"Bash({AP} scan ~/Astro/Processing/Sh2-105 --object … --telescope … --site …)", [
        "data Sh2-105 · 958 light headers read · 9 night/filter groups · 958 subs kept · 47.9 h",
        "  D1   768 × 180 s  gain 200  bin 1  7 night(s)  38.4 h",
        "  D2   190 × 180 s  gain 200  bin 1  2 night(s)  9.5 h",
        "rig.json OK"])),
    ("tool", ("pixinsight - run_wbpp (MCP)(input_dirs: [\"…/data/Sh2-105/lights\", \"…/data/Sh2-105/calibrations\"], output_dir: \"wbpp\", "
              "keywords: [{name: \"NIGHT\", mode: \"pre\"}], rejection: \"Auto\", local_normalization: true)", [
        "WBPP started headless · run id 20261106-153204"])),
    ("tool", ("pixinsight - wbpp_status (MCP)(run_id: \"20261106-153204\")", [
        "finished · exit code 0 · 41m 12s",
        "master/masterLight_FILTER-D1_EXPTIME-180.xisf",
        "master/masterLight_FILTER-D2_EXPTIME-180.xisf"])),
    ("say", "{a4}"),
    ("note", "{n1}"),
    ("tool", ("pixinsight - get_image_stats (MCP)(view_id: \"HOO_s3\")", [
        "median 0.251 · clampFractions at 1: R 0.0014, G 0.0009, B 0.0011"])),
    ("say", "{a5}"),
    ("user", "{u5}"),
    ("tool", ("pixinsight - export_image (MCP)(view_id: \"Sh2_105_Foraxx\", file_path: \"final/Sh2-105_Foraxx_2026-11-06.xisf\")", [
        "Wrote output/final/Sh2-105_Foraxx_2026-11-06.xisf (32-bit)"])),
    ("tool", (f"Bash({AP} report ~/Astro/Processing/Sh2-105 && {AP} doc ~/Astro/Processing/Sh2-105)", [
        "session report: output/doc/session-report.html",
        "doc: output/doc/index.html"])),
    ("tool", ("pixinsight - run_pjsr (MCP)(code: <agentic/work/icons.js>)", [
        "14 process instances serialized"])),
    ("tool", (f"Bash({AP} xpsm ~/Astro/Processing/Sh2-105 --pjsr-result agentic/work/icons-result.json)", [
        "Sh2-105_Foraxx_2026-11-06.xpsm: 14 icon(s)"])),
    ("say", "{a6}"),
    ("user", "{u6}"),
    ("tool", (f"Bash({AP} bundle ~/Astro/Processing/Sh2-105)", [
        "archive: output/Sh2-105_Foraxx_2026-11-06_processing.zip (41.3 MB)"])),
    ("tool", (f"{NB}(code: \"NebulisAPI.uploadProject(…) … NebulisAPI.publish('Sh2_105_Foraxx', 'Sh2-105', {{ nights: […], markProcessed: true }})\", async: true)", [
        "done · archive stored · image published under 9 nights · object marked Processed"])),
    ("say", "{a7}"),
]

USAGE = {
    "en": {
        "nav": "Use", "title": "Using it",
        "lead": "Open your coding agent in a terminal and ask in plain words. The agent loads the skill, then walks you through the stages, calling Nebulis and PixInsight as it goes. An example session:",
        "caption": "Example session, shortened. Numbers are illustrative.",
        "replay": "Replay", "skip": "Show all", "thinking": "Thinking…", "running": "Running…",
        "u1": "Process Sh2-105 with astro-processing.",
        "t1": "The user wants a full processing run. Stage 0: check Nebulis through its connector in PixInsight, then list the nights and pick the path from the filters.",
        "a1": "Nebulis connected through its PixInsight connector. Sh2-105 has 9 nights: 7 with D1, 2 with D2, 180 s, gain 200. That is the narrowband path. Signal-to-noise: D1 212, clean (goal 100); D2 81, about 4 h short. Process all 9 nights now?",
        "u2": "yes",
        "a2": "Sub review: 962 of 1,000 subs kept; the night of 09-12 lost 31 subs to clouds. On 09-08, 4 subs are graded fair: soft stars, FWHM 3.4 px against 2.6. Keep or reject them?",
        "u3": "reject the 4 soft ones",
        "t2": "One warning: D2 flats 3 days from the D2 nights. Allowed by rule R1 only if the rotator angle did not change. Ask, do not assume.",
        "a3": "Done in Nebulis. Calibration plan: 0 errors, 1 warning. The D2 flats are 3 days from the D2 nights, same filter. Was the rotator angle unchanged during the campaign?",
        "u4": "unchanged, accept",
        "a4": "WBPP finished: D1 master 38.4 h, D2 master 9.5 h, both 3-channel. Next, crop, BXT correction and plate solve: astrometry 0.08 px, pass. Then the gradient: proposal and preview below.",
        "n1": "gradient · channels · deconvolution · noise reduction · one approval each",
        "a5": "Three stretch candidates side by side. s3 clips 0.14 % of pixels to white, above the 0.1 % gate: rejected. s1 or s2?",
        "u5": "s2, and show me HOO against the Foraxx palette",
        "a6": "Foraxx kept. Exported final/Sh2-105_Foraxx_2026-11-06 as .xisf, .tif and .jpg, and wrote PROCESSING.md, the documentation page, the session report and 14 process icons. Store them with Sh2-105 in Nebulis?",
        "u6": "yes",
        "a7": "Stored in Nebulis: the archive under Project archives, with the stage report Nebulis shows on the object page, and the final image under its 9 nights. The final image is open in PixInsight; every other view of this session is closed.",
        "tips_title": "Good to know",
        "tips": [
            ("Pick up later, or go back", "Say “continue Sh2-105”: the agent reopens the files of the last phase done and resumes, even after PixInsight was closed. “The stretch was too strong” runs the stages again from there, without stacking again."),
            ("Step by step or autonomous", "Chosen at the start of each session: every stage waits for you, or only the palette, the stretch, the finish, the crop and the publication. “Continue on your own” switches; “keep a weaker denoise as my default” goes to your preferences."),
            ("With or without Nebulis", "Without it, point at your folders: “process the lights in ~/Astro/NGC7000”; nothing is copied. With it, “which subs were bad last night on NGC 6888?” uses only the nebulis skill."),
            ("Change a value", "Answer a proposal with another value (“denoise 0.4”); the agent keeps it for the rest of the session and logs it."),
            ("Process a mosaic", "Say “process the M 31 mosaic”. Panels without a name in their files? “Group the panels by pointing”."),
            ("Describe your rig", "Say “set up my rig” with a folder of recent lights: the profile is drafted from the headers, and you are asked only what they cannot say. Keep one per rig; each session picks the one that fits."),
        ],
    },
    "fr": {
        "nav": "Utiliser", "title": "Utilisation",
        "lead": "Ouvrez votre agent de code dans un terminal et demandez en langage courant. L'agent charge le skill, puis vous fait passer les étapes une à une en appelant Nebulis et PixInsight. Une session type :",
        "caption": "Session d'exemple, raccourcie. Les chiffres sont illustratifs.",
        "replay": "Rejouer", "skip": "Tout afficher", "thinking": "Réflexion…", "running": "Exécution…",
        "u1": "Traite Sh2-105 avec astro-processing.",
        "t1": "L'utilisateur veut un traitement complet. Étape 0 : vérifier Nebulis via son connecteur dans PixInsight, puis lister les nuits et choisir le chemin d'après les filtres.",
        "a1": "Nebulis connecté via son connecteur PixInsight. Sh2-105 compte 9 nuits : 7 en D1, 2 en D2, 180 s, gain 200. C'est le chemin narrowband. Signal sur bruit : D1 212, propre (objectif 100) ; D2 81, il manque environ 4 h. Je traite les 9 nuits maintenant ?",
        "u2": "oui",
        "a2": "Revue des subs : 962 sur 1 000 gardés ; la nuit du 12/09 a perdu 31 subs à cause des nuages. Le 08/09, 4 subs sont notés moyens : étoiles molles, FWHM 3,4 px contre 2,6. Je les garde ou je les rejette ?",
        "u3": "rejette les 4 subs mous",
        "t2": "Un avertissement : flats D2 à 3 jours des nuits D2. Admis par la règle R1 seulement si l'angle du rotateur n'a pas changé. Demander, ne rien supposer.",
        "a3": "C'est fait dans Nebulis. Plan de calibration : 0 erreur, 1 avertissement. Les flats D2 datent de 3 jours après les nuits D2, même filtre. L'angle du rotateur est-il resté le même pendant la campagne ?",
        "u4": "il n'a pas bougé, accepte",
        "a4": "WBPP terminé : master D1 38,4 h, master D2 9,5 h, tous deux en 3 canaux. Ensuite recadrage, correction BXT et résolution astrométrique : 0,08 px, validé. Puis le gradient : proposition et aperçu ci-dessous.",
        "n1": "gradient · canaux · déconvolution · débruitage · une validation à chaque fois",
        "a5": "Trois stretchs candidats côte à côte. s3 sature 0,14 % des pixels au blanc, au-delà du seuil de 0,1 % : rejeté. s1 ou s2 ?",
        "u5": "s2, et montre-moi HOO face à la palette Foraxx",
        "a6": "Foraxx retenue. Exporté final/Sh2-105_Foraxx_2026-11-06 en .xisf, .tif et .jpg, et rédigé PROCESSING.md, la page de documentation, le rapport de session et 14 icônes de process. Je les range avec Sh2-105 dans Nebulis ?",
        "u6": "oui",
        "a7": "Rangé dans Nebulis : l'archive sous Project archives, avec le rapport par étape que Nebulis affiche sur la page de l'objet, et l'image finale sous ses 9 nuits. L'image finale reste ouverte dans PixInsight ; toutes les autres vues de la session sont fermées.",
        "tips_title": "Bon à savoir",
        "tips": [
            ("Reprendre plus tard, ou revenir en arrière", "Dites « continue Sh2-105 » : l'agent rouvre les fichiers de la dernière phase terminée et reprend, même après la fermeture de PixInsight. « Le stretch était trop fort » refait les étapes à partir de là, sans réempiler."),
            ("Pas à pas ou autonome", "Choisi au début de chaque session : chaque étape vous attend, ou seulement la palette, le stretch, la finition, le cadrage et la publication. « Continue seul » bascule ; « garde un denoise plus léger par défaut » va dans vos préférences."),
            ("Avec ou sans Nebulis", "Sans lui, indiquez vos dossiers : « traite les lights de ~/Astro/NGC7000 » ; rien n'est copié. Avec lui, « quels subs étaient mauvais hier soir sur NGC 6888 ? » n'utilise que le skill nebulis."),
            ("Changer une valeur", "Répondez à une proposition avec une autre valeur (« denoise 0,4 ») ; l'agent la garde pour la suite de la session et la consigne."),
            ("Traiter une mosaïque", "Dites « traite la mosaïque de M 31 ». Des panneaux sans nom dans leurs fichiers ? « Regroupe les panneaux par pointage »."),
            ("Décrire votre setup", "Dites « configure mon setup » avec un dossier de lights récentes : le profil est rédigé d'après les en-têtes, et on ne vous demande que ce qu'ils ne disent pas. Un profil par setup ; chaque session prend celui qui correspond."),
        ],
    },
    "es": {
        "nav": "Uso", "title": "Cómo se usa",
        "lead": "Abre tu agente de código en un terminal y pide lo que quieras con tus palabras. El agente carga el skill y te guía por las etapas, llamando a Nebulis y a PixInsight sobre la marcha. Una sesión de ejemplo:",
        "caption": "Sesión de ejemplo, abreviada. Las cifras son ilustrativas.",
        "replay": "Repetir", "skip": "Ver todo", "thinking": "Pensando…", "running": "Ejecutando…",
        "u1": "Procesa Sh2-105 con astro-processing.",
        "t1": "El usuario quiere un procesado completo. Etapa 0: comprobar Nebulis a través de su conector en PixInsight, luego listar las noches y elegir la ruta según los filtros.",
        "a1": "Nebulis conectado a través de su conector de PixInsight. Sh2-105 tiene 9 noches: 7 con D1, 2 con D2, 180 s, ganancia 200. Es la ruta de banda estrecha. Señal/ruido: D1 212, limpio (objetivo 100); D2 81, faltan unas 4 h. ¿Proceso ya las 9 noches?",
        "u2": "sí",
        "a2": "Revisión de tomas: se conservan 962 de 1.000; la noche del 12/09 perdió 31 tomas por nubes. El 08/09, 4 tomas tienen nota media: estrellas blandas, FWHM 3,4 px frente a 2,6. ¿Las conservo o las descarto?",
        "u3": "descarta las 4 blandas",
        "t2": "Un aviso: flats D2 a 3 días de las noches D2. La regla R1 lo admite solo si el ángulo del rotador no cambió. Preguntar, no suponer.",
        "a3": "Hecho en Nebulis. Plan de calibración: 0 errores, 1 aviso. Los flats D2 son de 3 días después de las noches D2, mismo filtro. ¿El ángulo del rotador se mantuvo durante la campaña?",
        "u4": "no cambió, acepta",
        "a4": "WBPP terminado: máster D1 38,4 h, máster D2 9,5 h, ambos de 3 canales. Después, recorte, corrección BXT y resolución astrométrica: 0,08 px, correcto. Luego el gradiente: propuesta y vista previa abajo.",
        "n1": "gradiente · canales · deconvolución · reducción de ruido · una aprobación cada vez",
        "a5": "Tres estirados candidatos lado a lado. s3 satura el 0,14 % de los píxeles en blanco, por encima del umbral del 0,1 %: descartado. ¿s1 o s2?",
        "u5": "s2, y enséñame HOO frente a la paleta Foraxx",
        "a6": "Me quedo con Foraxx. Exportado final/Sh2-105_Foraxx_2026-11-06 en .xisf, .tif y .jpg, y redactados PROCESSING.md, la página de documentación, el informe de sesión y 14 iconos de proceso. ¿Los guardo con Sh2-105 en Nebulis?",
        "u6": "sí",
        "a7": "Guardado en Nebulis: el archivo en Project archives, con el informe por etapas que Nebulis muestra en la página del objeto, y la imagen final con sus 9 noches. La imagen final sigue abierta en PixInsight; el resto de vistas de la sesión están cerradas.",
        "tips_title": "Conviene saber",
        "tips": [
            ("Retomar más tarde, o volver atrás", "Di «continúa Sh2-105»: el agente reabre los archivos de la última fase terminada y sigue, incluso después de cerrar PixInsight. «El estirado quedó demasiado fuerte» rehace las etapas desde ahí, sin volver a apilar."),
            ("Paso a paso o autónomo", "Se elige al empezar cada sesión: cada etapa te espera, o solo la paleta, el estirado, el acabado, el encuadre y la publicación. «Sigue tú solo» cambia de modo; «guarda un denoise más suave por defecto» va a tus preferencias."),
            ("Con o sin Nebulis", "Sin él, indica tus carpetas: «procesa las lights de ~/Astro/NGC7000»; no se copia nada. Con él, «¿qué tomas salieron mal anoche en NGC 6888?» solo usa el skill nebulis."),
            ("Cambiar un valor", "Responde a una propuesta con otro valor («denoise 0,4»); el agente lo mantiene el resto de la sesión y lo registra."),
            ("Procesar un mosaico", "Di «procesa el mosaico de M 31». ¿Paneles sin nombre en sus archivos? «Agrupa los paneles por apuntado»."),
            ("Describir tu equipo", "Di «configura mi equipo» con una carpeta de lights recientes: el perfil se redacta a partir de las cabeceras y solo se te pregunta lo que no dicen. Un perfil por equipo; cada sesión elige el que corresponde."),
        ],
    },
    "it": {
        "nav": "Uso", "title": "Come si usa",
        "lead": "Apri il tuo agente di coding in un terminale e chiedi a parole tue. L'agente carica la skill e ti accompagna fase per fase, chiamando Nebulis e PixInsight strada facendo. Una sessione di esempio:",
        "caption": "Sessione di esempio, abbreviata. I numeri sono illustrativi.",
        "replay": "Riproduci", "skip": "Mostra tutto", "thinking": "Sto pensando…", "running": "In esecuzione…",
        "u1": "Elabora Sh2-105 con astro-processing.",
        "t1": "L'utente vuole un'elaborazione completa. Fase 0: controllare Nebulis tramite il suo connettore in PixInsight, poi elencare le notti e scegliere il percorso in base ai filtri.",
        "a1": "Nebulis collegato tramite il suo connettore PixInsight. Sh2-105 ha 9 notti: 7 con D1, 2 con D2, 180 s, gain 200. È il percorso a banda stretta. Rapporto segnale/rumore: D1 212, pulito (obiettivo 100); D2 81, mancano circa 4 h. Elaboro ora tutte e 9 le notti?",
        "u2": "sì",
        "a2": "Revisione dei sub: 962 su 1.000 tenuti; la notte del 12/09 ha perso 31 sub per le nuvole. L'08/09, 4 sub hanno voto medio: stelle morbide, FWHM 3,4 px contro 2,6. Li tengo o li scarto?",
        "u3": "scarta i 4 morbidi",
        "t2": "Un avviso: flat D2 a 3 giorni dalle notti D2. Ammesso dalla regola R1 solo se l'angolo del rotatore non è cambiato. Chiedere, non supporre.",
        "a3": "Fatto in Nebulis. Piano di calibrazione: 0 errori, 1 avviso. I flat D2 sono di 3 giorni dopo le notti D2, stesso filtro. L'angolo del rotatore è rimasto invariato durante la campagna?",
        "u4": "invariato, accetta",
        "a4": "WBPP finito: master D1 38,4 h, master D2 9,5 h, entrambi a 3 canali. Poi ritaglio, correzione BXT e risoluzione astrometrica: 0,08 px, superato. Quindi il gradiente: proposta e anteprima qui sotto.",
        "n1": "gradiente · canali · deconvoluzione · riduzione del rumore · un'approvazione ciascuno",
        "a5": "Tre stretch candidati affiancati. s3 satura di bianco lo 0,14 % dei pixel, oltre la soglia dello 0,1 %: scartato. s1 o s2?",
        "u5": "s2, e mostrami HOO a confronto con la palette Foraxx",
        "a6": "Tengo Foraxx. Esportato final/Sh2-105_Foraxx_2026-11-06 in .xisf, .tif e .jpg, e scritti PROCESSING.md, la pagina di documentazione, il report di sessione e 14 icone di processo. Li salvo con Sh2-105 in Nebulis?",
        "u6": "sì",
        "a7": "Salvato in Nebulis: l'archivio in Project archives, con il report per fasi che Nebulis mostra nella pagina dell'oggetto, e l'immagine finale con le sue 9 notti. L'immagine finale resta aperta in PixInsight; tutte le altre viste della sessione sono chiuse.",
        "tips_title": "Da sapere",
        "tips": [
            ("Riprendere più tardi, o tornare indietro", "Di' «continua Sh2-105»: l'agente riapre i file dell'ultima fase conclusa e riparte, anche dopo la chiusura di PixInsight. «Lo stretch era troppo forte» rifà le fasi da lì, senza integrare di nuovo."),
            ("Passo passo o autonomo", "Si sceglie all'inizio di ogni sessione: ogni fase ti aspetta, oppure solo palette, stretch, rifinitura, ritaglio e pubblicazione. «Continua da solo» cambia modalità; «tieni un denoise più leggero come predefinito» va nelle tue preferenze."),
            ("Con o senza Nebulis", "Senza, indica le tue cartelle: «elabora le light di ~/Astro/NGC7000»; non si copia nulla. Con Nebulis, «quali sub erano cattivi ieri sera su NGC 6888?» usa solo la skill nebulis."),
            ("Cambiare un valore", "Rispondi a una proposta con un altro valore («denoise 0,4»); l'agente lo tiene per il resto della sessione e lo registra."),
            ("Elaborare un mosaico", "Di «elabora il mosaico di M 31». Pannelli senza nome nei file? «Raggruppa i pannelli per puntamento»."),
            ("Descrivere la tua attrezzatura", "Di' «configura la mia attrezzatura» con una cartella di light recenti: il profilo viene redatto dalle intestazioni e ti viene chiesto solo ciò che non dicono. Un profilo per attrezzatura; ogni sessione sceglie quello giusto."),
        ],
    },
}


def resolve(text, strings):
    if text.startswith("{") and text.endswith("}"):
        return strings[text[1:-1]]
    return text

"""The hero's example: a session in the Astroagent panel, inside a PixInsight window drawn in HTML and CSS.

The session is the real Sh2-112 run (README, Results): Askar D1 and D2 dual-band filters, 180 s subs; 79 subs left
out before stacking, a whole hazy night among them (signal-to-noise 3.8 times lower than on the clear nights);
236 subs stacked, 11 h 48 min, 4 nights; HOO, SHO and a Foraxx-style palette compared, SII at 14 % of Ha turned SHO
blue-grey, so HOO was kept. The final image is site/results/SH2-112_HOO_2026-11-16.jpg (2048 × 1132).
Illustrative only: the stretch medians and clipping figures, and the plate-solving residual.

The skeleton (tool calls and their outputs) is shared by every language; what the user types, what the agent says
and thinks, and the text of its choice cards and approvals are translated. The panel's own controls (Recommended,
Send, Approve, Decline, the status badge, the footer) stay in English, as in the panel.
"""

AA = "astroagent - "  # the panel's MCP server, as the agent names its tools

# (kind, payload). Strings in {braces} are translated keys.
# Kinds: user (typed), ans (a card's answer, sent as the user's message), think (shown in the status badge), say,
# note, tool ((call, [output lines])), card ([(header, question, [(label, recommended)], chosen index)]),
# approve ((tool, text, detail)), job ((job bar label, result)), ws ((show, hide): image windows of the workspace).
SESSION = [
    ("user", "{u1}"),
    ("tool", (f"{AA}get_project_state(object: \"Sh2-112\")", ["no state: a new processing"])),
    ("tool", (f"{AA}check_environment", [
        "PixInsight 1.9.6 · WBPP, ImageSolver, SPCC, MGC, BXT, NXT, SXT",
        "Gaia DR3 · MARS · Nebulis connector, script API 2"])),
    ("say", "{a0}"),
    ("card", [("{c1_h}", "{c1_q}", [("{c1_o1}", True), ("{c1_o2}", False)], 0),
              ("{c2_h}", "{c2_q}", [("{c2_o1}", True), ("{c2_o2}", False), ("{c2_o3}", False), ("{c2_o4}", False)], 0)]),
    ("ans", "{c_ans1}"),
    ("tool", (f"{AA}nebulis_object(object: \"Sh2-112\", dest: \"{{workspace}}/data/Sh2-112\")", [
        "Askar D1 and D2, dual-band · 180 s · 315 subs",
        "Askar 91F · ZWO ASI585MC Air"])),
    ("say", "{a1}"),
    ("user", "{u2}"),
    ("tool", (f"{AA}nebulis_analysis(object: \"Sh2-112\")", [
        "measured 315/315 · 79 to leave out",
        "one night hazy: signal-to-noise 3.8 × lower than the clear nights"])),
    ("say", "{a2}"),
    ("user", "{u3}"),
    ("approve", ("nebulis_review", "{ap1}", "79 × keep: false · the hazy night included")),
    ("tool", (f"{AA}nebulis_review(object: \"Sh2-112\", decisions: [79 × {{frame, keep: false}}])", [
        "approved in the panel · updated 79, unmatched 0"])),
    ("tool", (f"{AA}nebulis_plan(object: \"Sh2-112\", dates: [4 nights])", [
        "lights 236 kept · darks, flats and bias matched · errors 0"])),
    ("say", "{a3}"),
    ("user", "{u4}"),
    ("tool", (f"{AA}nebulis_download(object: \"Sh2-112\", dest: \"{{workspace}}/data/Sh2-112\", dates: [4 nights])", [
        "job 1 started"])),
    ("job", ("Job 1 · nebulis_download", "job 1 ended · nebulis_download · lights 236 downloaded, 0 failed · calibration ready")),
    ("tool", (f"{AA}run_wbpp(input_dirs: [lights, calibrations], output_dir: \"SH2-112/wbpp\", "
              "weights: \"PSFSignal\", local_normalization: true, rejection: \"ESD\")", [
        "job 2 started · WBPP runs in this PixInsight"])),
    ("job", ("Job 2 · run_wbpp", "job 2 ended · run_wbpp · exit code 0 · masters D1, D2")),
    ("ws", ("masters", "")),
    ("say", "{a4}"),
    ("tool", (f"{AA}common_crop(view_ids: [\"D1\", \"D2\"])", ["the same crop for both masters"])),
    ("tool", (f"{AA}solve_image(id: \"D1\", copy_to: [\"D2\"])", [
        "solved · residual 0.08 px · Gate G3 passed",
        "solution copied to D2"])),
    ("ws", ("solved", "")),
    ("note", "{n1}"),
    ("tool", (f"{AA}stretch(view_id: \"HOO_s2\", method: \"colour_preserving\", target: 0.18)", [
        "median 0.180 · no channel clipped"])),
    ("tool", (f"{AA}arrange_workspace(compare: true, show: [\"HOO_s1\", \"HOO_s2\", \"HOO_s3\"])", [
        "__aa_compare: HOO_s1 · HOO_s2 · HOO_s3, side by side, labelled"])),
    ("ws", ("compare", "")),
    ("tool", (f"{AA}measure_saturation(view_id: \"HOO_s3\")", [
        "clipped to white: R 0.14 %, G 0.09 %, B 0.11 %"])),
    ("say", "{a5}"),
    ("card", [("{c3_h}", "{c3_q}", [("{c3_o1}", True), ("{c3_o2}", False)], 0)]),
    ("ans", "{c3_o1}"),
    ("think", "{t1}"),
    ("tool", (f"{AA}arrange_workspace(compare: true, show: [\"SH2_112_HOO\", \"SH2_112_SHO\", \"SH2_112_Foraxx\"])", [
        "__aa_compare: HOO · SHO · Foraxx, side by side, labelled"])),
    ("ws", ("palettes", "compare")),
    ("tool", (f"{AA}measure_colour(view_id: \"SH2_112_HOO\", narrowband: true)", [
        "flags: none · background 0.07, neutral · faint snr 24 · hues: red 0.52, cyan 0.41"])),
    ("say", "{a6}"),
    ("card", [("{c4_h}", "{c4_q}", [("HOO", True), ("Foraxx", False), ("SHO", False)], 0)]),
    ("ans", "HOO"),
    ("note", "{n2}"),
    ("tool", (f"{AA}export_image(view_id: \"SH2_112_HOO\", file_path: \"SH2-112/final/SH2-112_HOO_2026-11-16.xisf\")", [
        "wrote output/SH2-112/final/SH2-112_HOO_2026-11-16.xisf (32-bit)"])),
    ("tool", (f"{AA}export_image(view_id: \"SH2_112_HOO\", file_path: \"…_web.jpg\", long_side: 2048)", [
        "wrote output/SH2-112/final/SH2-112_HOO_2026-11-16_web.jpg · 2048 × 1132"])),
    ("ws", ("final", "palettes")),
    ("tool", (f"{AA}archive_project(name: \"SH2-112_HOO_2026-11-16\")", [
        "output/SH2-112/SH2-112_HOO_2026-11-16_processing.zip",
        "PixInsight project · finals · documentation page · session · nebulis/report.json"])),
    ("say", "{a7}"),
    ("user", "{u5}"),
    ("tool", (f"{AA}processing_notes(object: \"Sh2-112\", view_id: \"SH2_112_HOO\")", [
        "11 lines · Calibration and stacking: WBPP (darks, flats, bias; ESD rejection, PSF Signal Weight, local normalization)",
        "… · Palette: HOO (R = Ha, G = OIII, B = OIII) · Stars added back: screen blend · Export: sRGB ICC profile"])),
    ("approve", ("nebulis_publish", "{ap2}", "SH2_112_HOO → Sh2-112 · 4 nights · mark_processed: true · processing notes: 11 lines")),
    ("tool", (f"{AA}nebulis_publish(view_id: \"SH2_112_HOO\", object: \"Sh2-112\", nights: [4], mark_processed: true)", [
        "approved in the panel · published under 4 nights · Sh2-112 marked Processed"])),
    ("approve", ("nebulis_upload_project", "{ap3}", "SH2-112_HOO_2026-11-16_processing.zip")),
    ("tool", (f"{AA}nebulis_upload_project(path: \"…_processing.zip\", object: \"Sh2-112\")", ["job 3 started"])),
    ("job", ("Job 3 · nebulis_upload_project", "job 3 ended · nebulis_upload_project · archive stored with Sh2-112")),
    ("say", "{a8}"),
]

USAGE = {
    "en": {
        "caption": "An example session, shortened: the figures of Sh2-112 come from its real run; the stretch figures and the plate-solving residual are illustrative.",
        "replay": "Replay", "skip": "Show all",
        "u1": "start processing Sh2-112",
        "a0": "Every process this session needs is installed, and Nebulis answers through its connector. Two choices before we start:",
        "c1_h": "Mode", "c1_q": "How should we work?", "c1_o1": "Step by step", "c1_o2": "Autonomous",
        "c2_h": "Look", "c2_q": "Which look for the final image?", "c2_o1": "Warm", "c2_o2": "Natural", "c2_o3": "Vivid", "c2_o4": "From a reference image",
        "c_ans1": "Mode: Step by step\nLook: Warm",
        "a1": "Sh2-112 has 315 subs of 180 s in Nebulis, through the Askar D1 and D2 dual-band filters: the narrowband path, Ha and OIII from D1, SII from D2. Review the subs first?",
        "u2": "yes",
        "a2": "Frame Analysis: 79 of 315 subs to leave out, a whole hazy night among them (signal-to-noise 3.8 times lower than on the clear nights). That leaves 236 subs over 4 nights, 11 h 48 min. Record these verdicts in Nebulis?",
        "u3": "yes, leave them out",
        "ap1": "wants to change your Nebulis library: 79 subs marked as rejected, the hazy night included.",
        "a3": "Calibration plan: no errors, every light group has its darks and flats. Download and stack?",
        "u4": "go ahead",
        "a4": "WBPP finished: the D1 and D2 masters, 236 subs, 11 h 48 min. The log confirms ESD rejection, PSF Signal Weight and local normalization. Next: common crop, BXT correction, plate solving.",
        "n1": "gradient · Ha, OIII and SII · deconvolution · noise reduction · one choice each",
        "a5": "Three stretch candidates side by side in __aa_compare. s3 clips 0.14 % of pixels to white, above the 0.1 % of Gate G7: left out.",
        "c3_h": "Stretch", "c3_q": "Which stretch?", "c3_o1": "s2 · median 0.18", "c3_o2": "s1 · median 0.12",
        "t1": "SII is only 14 % of Ha: SHO will likely turn blue-grey. Show HOO, SHO and Foraxx side by side before recommending.",
        "a6": "HOO, SHO and Foraxx side by side. SII is only 14 % of Ha, so SHO turns blue-grey; HOO keeps the nebula's colours. I recommend HOO.",
        "c4_h": "Palette", "c4_q": "Which palette?",
        "n2": "look · local contrast · stars back · one choice each",
        "a7": "HOO kept, with the warm look. Exported as XISF and TIFF, plus a 2048 px web JPEG; the archive holds the PixInsight project, the finals, the documentation page and this conversation. Publish the image and store the archive in Nebulis?",
        "u5": "yes",
        "ap2": "wants to publish SH2_112_HOO under its 4 nights, with its processing notes, and mark Sh2-112 as Processed.",
        "ap3": "wants to store the project archive with Sh2-112 in your Nebulis library.",
        "a8": "Done: the final image is in Nebulis under its 4 nights, the archive with the stage report Nebulis shows on the object page. SH2_112_HOO stays open in PixInsight; the other views of this session are closed.",
        "tips": [
            ("Pick up later", "Say “resume Sh2-112”, or open the panel: a card offers to resume a recent project. The object's state knows the next stage, even after PixInsight was closed; File → Load Project offers its conversation too."),
            ("Step by step or autonomous", "Asked in a card at the start. Autonomous mode still stops on a failed gate, when there is no clear recommendation, and before the palette, the stretch, the crop and anything that leaves your computer."),
            ("With or without Nebulis", "Without it, give the folders of lights and calibration frames: the panel reads their headers and groups them by filter, exposure and night. Nothing is copied or changed."),
            ("Change a value", "Answer a proposal with another value (“denoise 0.4”) or type your own answer in a card; the agent keeps it and records it."),
            ("Ask about the image", "“What is this gradient?”, “show me Ha_s1”: the agent sees what PixInsight shows, the active view and the open images."),
            ("Long work as jobs", "WBPP, downloads and long processes run as jobs: the bar shows their time, the red stop button cancels them, and the agent carries on when they end."),
        ],
    },
    "fr": {
        "caption": "Une session d'exemple, raccourcie : les chiffres de Sh2-112 viennent de son traitement réel ; ceux du stretch et le résidu astrométrique sont illustratifs.",
        "replay": "Rejouer", "skip": "Tout afficher",
        "u1": "lance le traitement de Sh2-112",
        "a0": "Tous les process dont la session a besoin sont installés, et Nebulis répond via son connecteur. Deux choix avant de commencer :",
        "c1_h": "Mode", "c1_q": "Comment veux-tu travailler ?", "c1_o1": "Pas à pas", "c1_o2": "Autonome",
        "c2_h": "Rendu", "c2_q": "Quel rendu pour l'image finale ?", "c2_o1": "Chaud", "c2_o2": "Naturel", "c2_o3": "Vif", "c2_o4": "D'après une image de référence",
        "c_ans1": "Mode : Pas à pas\nRendu : Chaud",
        "a1": "Sh2-112 compte 315 subs de 180 s dans Nebulis, avec les filtres dual-band Askar D1 et D2 : c'est le chemin narrowband, Ha et OIII tirés du D1, SII du D2. Je commence par la revue des subs ?",
        "u2": "oui",
        "a2": "Frame Analysis : 79 subs sur 315 à écarter, dont une nuit voilée entière (rapport signal sur bruit 3,8 fois plus faible que les nuits claires). Il reste 236 subs sur 4 nuits, soit 11 h 48 min. J'enregistre ces verdicts dans Nebulis ?",
        "u3": "oui, écarte-les",
        "ap1": "veut modifier votre bibliothèque Nebulis : 79 subs marqués comme rejetés, nuit voilée comprise.",
        "a3": "Plan de calibration : aucune erreur, chaque groupe de lights a ses darks et ses flats. Je télécharge et j'empile ?",
        "u4": "vas-y",
        "a4": "WBPP terminé : les masters D1 et D2, 236 subs, 11 h 48 min. Le journal confirme la réjection ESD, la pondération PSF Signal Weight et la normalisation locale. Ensuite : recadrage commun, correction BXT, résolution astrométrique.",
        "n1": "gradient · Ha, OIII et SII · déconvolution · débruitage · un choix à chaque fois",
        "a5": "Trois stretchs candidats côte à côte dans __aa_compare. s3 sature 0,14 % des pixels au blanc, au-delà des 0,1 % du contrôle G7 : écarté.",
        "c3_h": "Stretch", "c3_q": "Quel stretch ?", "c3_o1": "s2 · médiane 0,18", "c3_o2": "s1 · médiane 0,12",
        "t1": "Le SII ne fait que 14 % du Ha : le SHO risque de tirer vers le gris-bleu. Montrer HOO, SHO et Foraxx côte à côte avant de recommander.",
        "a6": "HOO, SHO et Foraxx côte à côte. Le SII ne fait que 14 % du Ha, donc le SHO tire vers le gris-bleu ; le HOO garde les couleurs de la nébuleuse. Je recommande le HOO.",
        "c4_h": "Palette", "c4_q": "Quelle palette ?",
        "n2": "rendu · contraste local · étoiles réintégrées · un choix à chaque fois",
        "a7": "HOO retenue, avec le rendu chaud. Exportée en XISF et TIFF, plus un JPEG web de 2048 px ; l'archive contient le projet PixInsight, les fichiers finaux, la page de documentation et cette conversation. Je publie l'image et je range l'archive dans Nebulis ?",
        "u5": "oui",
        "ap2": "veut publier SH2_112_HOO sous ses 4 nuits, avec ses notes de traitement, et marquer Sh2-112 comme traité.",
        "ap3": "veut ranger l'archive du projet avec Sh2-112 dans votre bibliothèque Nebulis.",
        "a8": "C'est fait : l'image finale est dans Nebulis sous ses 4 nuits, l'archive avec le rapport par étape que Nebulis affiche sur la page de l'objet. SH2_112_HOO reste ouverte dans PixInsight ; les autres vues de la session sont fermées.",
        "tips": [
            ("Reprendre plus tard", "Dites « reprends Sh2-112 », ou ouvrez simplement le panneau : une carte propose de reprendre un projet récent. L'état de l'objet indique l'étape suivante, même après la fermeture de PixInsight ; File → Load Project propose aussi sa conversation."),
            ("Pas à pas ou autonome", "Demandé dans une carte au début. En mode autonome, l'agent s'arrête quand même sur un contrôle échoué, quand aucune option ne s'impose, et avant la palette, le stretch, le cadrage et tout ce qui quitte votre ordinateur."),
            ("Avec ou sans Nebulis", "Sans lui, indiquez vos dossiers de lights et de calibration : le panneau lit leurs en-têtes et les regroupe par filtre, temps de pose et nuit. Rien n'est copié ni modifié."),
            ("Changer une valeur", "Répondez à une proposition avec une autre valeur (« denoise 0,4 ») ou tapez votre propre réponse dans une carte ; l'agent la garde et la consigne."),
            ("Poser une question sur l'image", "« D'où vient ce gradient ? », « montre-moi Ha_s1 » : l'agent voit ce que PixInsight affiche, la vue active et les images ouvertes."),
            ("Les traitements longs en tâches", "WBPP, les téléchargements et les process longs tournent en tâches : la barre affiche leur durée, le bouton rouge les arrête, et l'agent reprend quand elles se terminent."),
        ],
    },
    "es": {
        "caption": "Una sesión de ejemplo, abreviada: las cifras de Sh2-112 salen de su procesado real; las del estirado y el residuo astrométrico son ilustrativas.",
        "replay": "Repetir", "skip": "Ver todo",
        "u1": "empieza a procesar Sh2-112",
        "a0": "Todos los procesos que necesita la sesión están instalados, y Nebulis responde a través de su conector. Dos decisiones antes de empezar:",
        "c1_h": "Modo", "c1_q": "¿Cómo trabajamos?", "c1_o1": "Paso a paso", "c1_o2": "Autónomo",
        "c2_h": "Aspecto", "c2_q": "¿Qué aspecto para la imagen final?", "c2_o1": "Cálido", "c2_o2": "Natural", "c2_o3": "Vivo", "c2_o4": "Según una imagen de referencia",
        "c_ans1": "Modo: Paso a paso\nAspecto: Cálido",
        "a1": "Sh2-112 tiene 315 tomas de 180 s en Nebulis, con los filtros de banda dual Askar D1 y D2: es la ruta de banda estrecha, Ha y OIII del D1, SII del D2. ¿Reviso primero las tomas?",
        "u2": "sí",
        "a2": "Frame Analysis: 79 de 315 tomas para descartar, entre ellas una noche entera con velo (relación señal/ruido 3,8 veces menor que en las noches despejadas). Quedan 236 tomas en 4 noches, 11 h 48 min. ¿Guardo estos veredictos en Nebulis?",
        "u3": "sí, descártalas",
        "ap1": "quiere cambiar tu biblioteca de Nebulis: 79 tomas marcadas como descartadas, incluida la noche con velo.",
        "a3": "Plan de calibración: ningún error, cada grupo de lights tiene sus darks y sus flats. ¿Descargo y apilo?",
        "u4": "adelante",
        "a4": "WBPP terminado: los másteres D1 y D2, 236 tomas, 11 h 48 min. El registro confirma el rechazo ESD, los pesos PSF Signal Weight y la normalización local. Ahora: recorte común, corrección BXT, resolución astrométrica.",
        "n1": "gradiente · Ha, OIII y SII · deconvolución · reducción de ruido · una decisión cada vez",
        "a5": "Tres estirados candidatos lado a lado en __aa_compare. s3 satura el 0,14 % de los píxeles en blanco, por encima del 0,1 % del control G7: descartado.",
        "c3_h": "Estirado", "c3_q": "¿Qué estirado?", "c3_o1": "s2 · mediana 0,18", "c3_o2": "s1 · mediana 0,12",
        "t1": "El SII es solo el 14 % del Ha: el SHO probablemente quedará gris azulado. Mostrar HOO, SHO y Foraxx lado a lado antes de recomendar.",
        "a6": "HOO, SHO y Foraxx lado a lado. El SII es solo el 14 % del Ha, así que el SHO queda gris azulado; el HOO conserva los colores de la nebulosa. Recomiendo HOO.",
        "c4_h": "Paleta", "c4_q": "¿Qué paleta?",
        "n2": "aspecto · contraste local · estrellas de vuelta · una decisión cada vez",
        "a7": "Me quedo con HOO, con el aspecto cálido. Exportada en XISF y TIFF, más un JPEG web de 2048 px; el archivo contiene el proyecto de PixInsight, los finales, la página de documentación y esta conversación. ¿Publico la imagen y guardo el archivo en Nebulis?",
        "u5": "sí",
        "ap2": "quiere publicar SH2_112_HOO con sus 4 noches, con sus notas de procesado, y marcar Sh2-112 como procesado.",
        "ap3": "quiere guardar el archivo del proyecto con Sh2-112 en tu biblioteca de Nebulis.",
        "a8": "Hecho: la imagen final está en Nebulis con sus 4 noches, y el archivo con el informe por etapas que Nebulis muestra en la página del objeto. SH2_112_HOO sigue abierta en PixInsight; el resto de vistas de la sesión están cerradas.",
        "tips": [
            ("Retomar más tarde", "Di «retoma Sh2-112», o simplemente abre el panel: una tarjeta propone retomar un proyecto reciente. El estado del objeto sabe cuál es la siguiente etapa, incluso después de cerrar PixInsight; File → Load Project también ofrece su conversación."),
            ("Paso a paso o autónomo", "Se pregunta en una tarjeta al empezar. En modo autónomo el agente se detiene igualmente ante un control fallido, cuando ninguna opción destaca, y antes de la paleta, el estirado, el encuadre y todo lo que sale de tu ordenador."),
            ("Con o sin Nebulis", "Sin él, indica tus carpetas de lights y de calibración: el panel lee sus cabeceras y las agrupa por filtro, exposición y noche. No se copia ni se cambia nada."),
            ("Cambiar un valor", "Responde a una propuesta con otro valor («denoise 0,4») o escribe tu propia respuesta en una tarjeta; el agente lo mantiene y lo registra."),
            ("Preguntar por la imagen", "«¿De dónde viene este gradiente?», «enséñame Ha_s1»: el agente ve lo que muestra PixInsight, la vista activa y las imágenes abiertas."),
            ("El trabajo largo, en tareas", "WBPP, las descargas y los procesos largos se ejecutan como tareas: la barra muestra su tiempo, el botón rojo las cancela y el agente sigue cuando terminan."),
        ],
    },
    "it": {
        "caption": "Una sessione di esempio, abbreviata: i numeri di Sh2-112 vengono dalla sua elaborazione reale; quelli dello stretch e il residuo astrometrico sono illustrativi.",
        "replay": "Riproduci", "skip": "Mostra tutto",
        "u1": "inizia a elaborare Sh2-112",
        "a0": "Tutti i processi che servono alla sessione sono installati, e Nebulis risponde tramite il suo connettore. Due scelte prima di cominciare:",
        "c1_h": "Modalità", "c1_q": "Come lavoriamo?", "c1_o1": "Passo passo", "c1_o2": "Autonoma",
        "c2_h": "Resa", "c2_q": "Quale resa per l'immagine finale?", "c2_o1": "Calda", "c2_o2": "Naturale", "c2_o3": "Vivace", "c2_o4": "Da un'immagine di riferimento",
        "c_ans1": "Modalità: Passo passo\nResa: Calda",
        "a1": "Sh2-112 ha 315 sub da 180 s in Nebulis, con i filtri dual-band Askar D1 e D2: è il percorso a banda stretta, Ha e OIII dal D1, SII dal D2. Comincio dalla revisione dei sub?",
        "u2": "sì",
        "a2": "Frame Analysis: 79 sub su 315 da escludere, tra cui un'intera notte velata (rapporto segnale/rumore 3,8 volte più basso delle notti limpide). Restano 236 sub su 4 notti, 11 h 48 min. Registro questi verdetti in Nebulis?",
        "u3": "sì, escludili",
        "ap1": "vuole modificare la tua libreria Nebulis: 79 sub segnati come scartati, compresa la notte velata.",
        "a3": "Piano di calibrazione: nessun errore, ogni gruppo di light ha i suoi dark e flat. Scarico e integro?",
        "u4": "vai pure",
        "a4": "WBPP finito: i master D1 e D2, 236 sub, 11 h 48 min. Il log conferma la reiezione ESD, i pesi PSF Signal Weight e la normalizzazione locale. Ora: ritaglio comune, correzione BXT, risoluzione astrometrica.",
        "n1": "gradiente · Ha, OIII e SII · deconvoluzione · riduzione del rumore · una scelta ciascuno",
        "a5": "Tre stretch candidati affiancati in __aa_compare. s3 satura di bianco lo 0,14 % dei pixel, oltre lo 0,1 % del controllo G7: escluso.",
        "c3_h": "Stretch", "c3_q": "Quale stretch?", "c3_o1": "s2 · mediana 0,18", "c3_o2": "s1 · mediana 0,12",
        "t1": "L'SII è solo il 14 % dell'Ha: l'SHO probabilmente virerà al grigio-azzurro. Mostrare HOO, SHO e Foraxx affiancati prima di consigliare.",
        "a6": "HOO, SHO e Foraxx affiancati. L'SII è solo il 14 % dell'Ha, quindi l'SHO vira al grigio-azzurro; l'HOO conserva i colori della nebulosa. Consiglio HOO.",
        "c4_h": "Palette", "c4_q": "Quale palette?",
        "n2": "resa · contrasto locale · stelle reinserite · una scelta ciascuno",
        "a7": "Tengo HOO, con la resa calda. Esportata in XISF e TIFF, più un JPEG per il web da 2048 px; l'archivio contiene il progetto PixInsight, i file finali, la pagina di documentazione e questa conversazione. Pubblico l'immagine e salvo l'archivio in Nebulis?",
        "u5": "sì",
        "ap2": "vuole pubblicare SH2_112_HOO con le sue 4 notti, con le sue note di elaborazione, e segnare Sh2-112 come elaborato.",
        "ap3": "vuole salvare l'archivio del progetto con Sh2-112 nella tua libreria Nebulis.",
        "a8": "Fatto: l'immagine finale è in Nebulis con le sue 4 notti, l'archivio con il report per fasi che Nebulis mostra nella pagina dell'oggetto. SH2_112_HOO resta aperta in PixInsight; le altre viste della sessione sono chiuse.",
        "tips": [
            ("Riprendere più tardi", "Di' «riprendi Sh2-112», o apri semplicemente il pannello: una scheda propone di riprendere un progetto recente. Lo stato dell'oggetto conosce la fase successiva, anche dopo la chiusura di PixInsight; File → Load Project propone anche la sua conversazione."),
            ("Passo passo o autonomo", "Si sceglie in una scheda all'inizio. In modalità autonoma l'agente si ferma comunque su un controllo fallito, quando nessuna opzione prevale, e prima di palette, stretch, ritaglio e di tutto ciò che lascia il tuo computer."),
            ("Con o senza Nebulis", "Senza, indica le cartelle di light e di calibrazione: il pannello legge le intestazioni e le raggruppa per filtro, posa e notte. Nulla viene copiato o modificato."),
            ("Cambiare un valore", "Rispondi a una proposta con un altro valore («denoise 0,4») o scrivi la tua risposta in una scheda; l'agente lo tiene e lo registra."),
            ("Chiedere dell'immagine", "«Da dove viene questo gradiente?», «mostrami Ha_s1»: l'agente vede ciò che mostra PixInsight, la vista attiva e le immagini aperte."),
            ("Il lavoro lungo come job", "WBPP, i download e i processi lunghi girano come job: la barra mostra il tempo, il pulsante rosso li annulla e l'agente riprende quando finiscono."),
        ],
    },
}


def resolve(text, strings):
    if text.startswith("{") and text.endswith("}") and text[1:-1] in strings:
        return strings[text[1:-1]]
    return text

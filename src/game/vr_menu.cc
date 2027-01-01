#include "game/vr_layout.h"
#include "game/vr_names.h"
#include "deusex/headset_menus.h"
#include "game/vr_play.h"
#include "game/vr_wheel.h"

namespace game {
    namespace {
        struct Text {
            const char* choice;
            const char* action;
            const char* actionPt;
            const char* help;
            const char* helpPt;
        };

        constexpr Text Texts[] = {
            { "MenuChoice_VRControls", "|&Controllers", "|&Controles",
                "Shows what every button does, on the headset's controllers and on a game controller.",
                "Mostra o que cada botão faz, nos controles do visor e em um controle de jogo." },
            { "MenuChoice_VRLeftHanded", "|&Left-Handed", "Ca|&nhoto",
                "Holds weapons and items in the left hand, and exchanges what the two controllers do.",
                "Segura armas e itens na mão esquerda e troca as funções dos dois controles." },
            { "MenuChoice_VRScopeAtEye", "|&Scope at the Eye", "Mira ao |&Olho",
                "Hold a weapon with a scope, or the binoculars, at eye level in front of you to look through it. With Two-Handed Aiming on, steady the gun first. Holding the trigger of the free hand always works.",
                "Segure uma arma com mira, ou o binóculo, à altura dos olhos, à sua frente, para olhar por ela. Com Mirar com Duas Mãos ligado, firme a arma antes. Segurar o gatilho da mão livre sempre funciona." },
            { "MenuChoice_VRTwoHanded", "T|&wo-Handed Aiming", "Mirar com |&Duas Mãos",
                "Hold the free hand along the barrel of a gun, beside the other hand or behind it, and squeeze its grip to steady the aim. Away from the gun, the grip still opens the augmentation wheel.",
                "Leve a mão livre ao cano da arma, ao lado da outra mão ou atrás dela, e aperte o botão lateral para firmar a mira. Longe da arma, ele continua abrindo a roda de implantes." },
            { "MenuChoice_VREnhancements", "VR Visual |&Enhancements", "|&Melhorias Visuais em VR",
                "Adds things that the original game did not show, such as the laser's beam, gun modifications and the shimmer of a cloak.",
                "Adiciona o que o jogo original não mostrava, como o feixe do laser, acessórios nas armas e a camuflagem." },
            { "MenuChoice_VRTracker", "Completion |&Tracker", "|&Rastreador",
                "Lists what is left to find in this mission beside the Goals screen, can point the way to it, and shows whether a body has anything on it.",
                "Lista o que falta encontrar nesta missão ao lado da tela de Objetivos, pode apontar o caminho e mostra se um corpo tem algo." },
            { "MenuChoice_VRResolution", "Headset |&Resolution", "|&Resolução do Visor",
                "Size of each eye's picture compared with what the headset recommends. Higher is sharper and costs more performance.",
                "Tamanho da imagem de cada olho em relação ao recomendado pelo visor. Valores maiores são mais nítidos e reduzem o desempenho." },
#ifdef __ANDROID__
            { "MenuChoice_VRFoveation", "|&Foveated Rendering", "Renderização |&Foveada",
                "Draws the edges of the view with less detail, where the lenses are blurry anyway. Higher settings gain more performance.",
                "Desenha as bordas da visão com menos detalhe, onde as lentes já são desfocadas. Valores maiores melhoram mais o desempenho." },
            { "MenuChoice_VRRefreshRate", "Refresh R|&ate", "|&Taxa de Atualização",
                "How often the headset shows a new picture. If the game cannot keep up with a higher rate, 72 Hz is smoother.",
                "Quantas vezes por segundo o visor mostra uma nova imagem. Se o jogo não acompanhar uma taxa maior, 72 Hz é mais suave." },
#endif
            { "MenuChoice_VRGamepad", "|&Controller", "Co|&ntrole",
                "Dead zones, curves and sensitivity of a game controller's sticks. The headset's own controllers do not need it.",
                "Zonas mortas, curvas e sensibilidade dos analógicos de um controle de jogo. Os controles do visor não precisam disso." },
            { "MenuChoice_VRAutosave", "|&Autosave", "Salvamento A|&utomático",
                "Saves the game by itself every few minutes.",
                "Salva o jogo sozinho a cada poucos minutos." },
            { "MenuChoice_VRControlsShown", "Show |&Buttons of", "Mostrar |&Botões de",
                "You can play with either one. The game follows the one that you used last.",
                "Você pode jogar com qualquer um. O jogo segue o que você usou por último." },
        };

        constexpr size_t ShownText = std::size(Texts) - 1;
        constexpr size_t AutosaveText = ShownText - 1;
        constexpr size_t SticksText = ShownText - 2;

        // Made for a monitor.
        constexpr const char* Hidden[] = {
            // The head looks around, and a click always switches between crouching and standing.
            "MenuChoice_InvertMouse", "MenuChoice_MouseSensitivity", "MenuChoice_ToggleCrouch",
            // The headset sets the pace itself.
            "MenuChoice_VSync", "MenuChoice_FrameRateLimit",
            // The lenses decide how much is in view, and the rest is always drawn in full quality.
            "MenuChoice_FullScreen", "MenuChoice_FieldOfView", "MenuChoice_Resolution", "MenuChoice_TextureColorBits",
            "MenuChoice_WorldTextureDetail", "MenuChoice_ObjectTextureDetail", "MenuChoice_DetailTextures", "MenuChoice_Decals",
        };

        int32_t& number(dx::UObject* object, const char* name)
        {
            return *reinterpret_cast<int32_t*>(object->propertyAddress(dx::Name(name)));
        }

        dx::UObject*& choiceAt(dx::UClass* page, int index)
        {
            return *reinterpret_cast<dx::UObject**>(page->defaultObject->propertyAddress(dx::Name("choices"), index));
        }

        void setText(dx::UObject* object, const char* name, const char* text, int index = 0)
        {
            *reinterpret_cast<std::string*>(object->propertyAddress(dx::Name(name), index)) = dx::deusex::utf8ToCp1252(text);
        }

        // Makes a page that has room for some rows shorter, so that fewer fit.
        void shortenPage(dx::UClass* page, int from, int to)
        {
            dx::UObject* defaults = page->defaultObject;
            const int spare = (from - to) * number(defaults, "choiceVerticalGap");
            if (spare <= 0) {
                return;
            }
            const int end = number(defaults, "choiceStartY") + to * number(defaults, "choiceVerticalGap") - 4;
            int32_t& height = number(defaults, "ClientHeight");
            dx::deusex::spliceMenuBackground(defaults, height, number(defaults, "textureRows") * 256);
            dx::deusex::spliceMenuBackground(defaults, end, end + spare);
            height -= spare;
            number(defaults, "helpPosY") -= spare;
        }

        // Extra pages are copies of the game's options page, which has nine rows.
        constexpr int OriginalRows = 9;

        // A page that was made longer may have lost the lower end of its background. This brings the original back.
        void restorePage(dx::UClass* page)
        {
            dx::UObject* defaults = page->defaultObject;
            dx::UObject* original = page->superClass()->defaultObject;
            for (const char* name : { "textureRows", "ClientHeight", "helpPosY" }) {
                number(defaults, name) = number(original, name);
            }
            const dx::Name tiles("clientTextures");
            for (int i = 0; i < page->findProperty(tiles)->arrayDim; i++) {
                *reinterpret_cast<dx::UObject**>(defaults->propertyAddress(tiles, i)) = *reinterpret_cast<dx::UObject**>(original->propertyAddress(tiles, i));
            }
        }

        // Sets the page up for that many rows. Many rows are closer together, so that the page stays within the picture.
        void fitRows(dx::UClass* page, int rows)
        {
            constexpr int roomy = 8;
            constexpr int button = 21;
            if (rows <= roomy) {
                shortenPage(page, OriginalRows, rows);
                return;
            }
            dx::UObject* defaults = page->defaultObject;
            int32_t& gap = number(defaults, "choiceVerticalGap");
            int32_t& height = number(defaults, "ClientHeight");
            const int start = number(defaults, "choiceStartY");
            const int closer = std::min(gap - gap * roomy / rows, gap - button - 4);
            const int more = (rows - OriginalRows) * gap;
            const int end = start + roomy * gap - 4;
            dx::deusex::spliceMenuBackground(defaults, height, number(defaults, "textureRows") * 256);
            // The ninth frame is a slider's. Copies of the ones above take its place.
            dx::deusex::spliceMenuBackground(defaults, end, end + gap);
            dx::deusex::spliceMenuBackground(defaults, end, end - (rows - roomy) * gap);
            // The background has a frame around each row. What lies between two of them gets smaller.
            for (int row = rows - 1; row >= 0; row--) {
                const int below = start + row * gap + button + 2;
                dx::deusex::spliceMenuBackground(defaults, below, below + closer);
            }
            const int change = more - rows * closer;
            height += change;
            number(defaults, "helpPosY") += change;
            gap -= closer;
        }

        // A row that opens another page, like the one for the controllers.
        void addPageRow(dx::UClass* page, int row, const Text& text)
        {
            dx::UClass* choice = dx::objects::createSubclass(game::vrnames::cls(std::string("DeusEx.") + Texts[0].choice), dx::Name(text.choice));
            setText(choice->defaultObject, "actionText", text.action);
            setText(choice->defaultObject, "helpText", text.help);
            choiceAt(page, row) = choice;
        }

        // Takes the rows out that make no sense in a headset, and closes the gaps. Leaves room for the rows that are added below.
        void hideRows(dx::UClass* page, int added = 0)
        {
            const int slots = page->findProperty(dx::Name("choices"))->arrayDim;
            int rows = 0;
            int kept = 0;
            for (int i = 0; i < slots; i++) {
                dx::UObject* choice = choiceAt(page, i);
                if (!choice) {
                    continue;
                }
                rows++;
                choiceAt(page, i) = nullptr;
                if (std::none_of(std::begin(Hidden), std::end(Hidden), [&](const char* name) { return choice->name == dx::Name(name); })) {
                    choiceAt(page, kept++) = choice;
                }
            }
            if (rows > OriginalRows && kept < OriginalRows) {
                restorePage(page);
                rows = OriginalRows;
            }
            shortenPage(page, rows, kept + added);
        }

        void setDefault(const char* choice, int value)
        {
            if (dx::UClass* found = game::vrnames::cls(std::string("DeusEx.") + choice)) {
                number(found->defaultObject, "defaultValue") = value;
            }
        }

        dx::UFunction* loadSwitch = nullptr;

        // Restore Defaults writes 1 for On, but these rows only know True. They would show Off, and save that.
        void onLoadSwitch(dx::UObject* object, dx::Frame& stack, void*)
        {
            dx::vm::finish(stack);
            const uint32_t flags = loadSwitch->functionFlags;
            loadSwitch->functionFlags &= ~static_cast<uint32_t>(dx::FUNC_Native);
            dx::vm::Call(object, loadSwitch).run();
            loadSwitch->functionFlags = flags;

            constexpr std::string_view prefix = "ini:Engine.Engine.";
            const std::string setting = *reinterpret_cast<const std::string*>(object->propertyAddress(dx::Name("configSetting")));
            const size_t gap = setting.find(' ');
            if (gap == std::string::npos || setting.rfind(prefix, 0) != 0) {
                return;
            }
            const std::string section = dx::config::system().get("Engine.Engine", setting.substr(prefix.size(), gap - prefix.size())).value_or("");
            if (dx::config::system().get(section, setting.substr(gap + 1)).value_or("") == "1") {
                dx::vm::Call(object, dx::Name("SetValue")).i(1).run();
            }
        }

        void repairSwitches()
        {
            dx::UClass* row = game::vrnames::cls("DeusEx.MenuChoice_DetailTextures");
            dx::UFunction* function = row ? row->findFunction(dx::Name("LoadSetting")) : nullptr;
            if (function && !loadSwitch) {
                loadSwitch = function;
                function->functionFlags |= dx::FUNC_Native;
                function->native = &onLoadSwitch;
            }
        }
    }

    // The game's own settings pages without what is no use in a headset, and the VR pages. Returns the one with the VR options.
    dx::UClass* VrPlay::addMenus(dx::UClass*, dx::UClass* graphics)
    {
        repairSwitches();
        hideRows(graphics);
        if (dx::UClass* controls = game::vrnames::cls("DeusEx.MenuScreenControls")) {
            hideRows(controls, 2);
            int row = 0;
            while (choiceAt(controls, row)) {
                row++;
            }
            addEnumChoice(controls, row++, "MenuChoice_RumbleStrength", "|&Vibration", "How strongly the controllers vibrate for weapons, explosions, damage, impacts and tools.",
                "RumbleStrength", { "Off", "Low", "Medium", "High" }, static_cast<int>(RumbleStrength::Medium));
            // Two equal values, since a press goes to the next one. The setting only keeps the row happy.
            addEnumChoice(controls, row, Texts[0].choice, Texts[0].action, Texts[0].help, "VRControls", { "Show", "Show" }, 0);
        }
        // Restore Defaults returns to the VR preset.
        setDefault("MenuChoice_Anisotropy", 2);
        setDefault("MenuChoice_Trilinear", 1);
        setDefault("MenuChoice_Multisampling", 1);
        setDefault("MenuChoice_DetailDistance", 1);

        if (dx::UClass* display = game::vrnames::cls("DeusEx.MenuScreenDisplay")) {
#ifdef __ANDROID__
            constexpr int added = 4;
#else
            constexpr int added = 2;
#endif
            hideRows(display, added);
            int row = 0;
            while (choiceAt(display, row)) {
                row++;
            }
            addEnumChoice(display, row++, Texts[6].choice, Texts[6].action, Texts[6].help, "VRResolution", { "80%", "90%", "100%", "110%", "120%", "130%" }, vrgraphics::VrResolution);
#ifdef __ANDROID__
            // Players choose these in the PC headset software.
            addEnumChoice(display, row++, Texts[7].choice, Texts[7].action, Texts[7].help, "VRFoveation", { "Off", "Low", "Medium", "High" }, vrgraphics::StandardFoveation);
            addEnumChoice(display, row++, Texts[8].choice, Texts[8].action, Texts[8].help, "VRRefreshRate", { "72 Hz", "80 Hz", "90 Hz", "120 Hz" }, 0);
#endif
            addSwitchChoice(display, row, Texts[4].choice, Texts[4].action, Texts[4].help, vrgraphics::EnhancementsKey, true);
        }

        vrOptionsScreen = createScreen("MenuScreenVROptions", "VR Options");
        int rows = 0;
        addSwitchChoice(vrOptionsScreen, rows++, Texts[1].choice, Texts[1].action, Texts[1].help, vrgraphics::LeftHandedKey, false);
        addSwitchChoice(vrOptionsScreen, rows++, Texts[2].choice, Texts[2].action, Texts[2].help, vrgraphics::EyeScopeKey, true);
        addSwitchChoice(vrOptionsScreen, rows++, Texts[3].choice, Texts[3].action, Texts[3].help, vrgraphics::TwoHandedKey, true);
        addSwitchChoice(vrOptionsScreen, rows++, Texts[5].choice, Texts[5].action, Texts[5].help, vrgraphics::TrackerKey, false);
        // Two pages from the settings menu, which is long enough without them. The rows open them as the one for the controllers does.
        for (const size_t text : { SticksText, AutosaveText }) {
            addPageRow(vrOptionsScreen, rows++, Texts[text]);
        }
        fitRows(vrOptionsScreen, rows);

        vrControlsScreen = createScreen("MenuScreenVRControls", "Controllers");
        addEnumChoice(vrControlsScreen, 0, Texts[ShownText].choice, Texts[ShownText].action, Texts[ShownText].help, vrlayout::ShownKey, { "Motion Controllers", "Game Controller" }, 0);
        number(game::vrnames::cls(std::string("DeusEx.") + Texts[ShownText].choice)->defaultObject, "defaultInfoWidth") = 170;
        vrlayout::prepare(vrControlsScreen);
        vrwheel::prepare();
        dx::deusex::configurePageChoice(game::vrnames::cls(std::string("DeusEx.") + Texts[0].choice), [this](dx::UObject* choice) {
            for (const auto& [row, page] : { std::pair(SticksText, "DXController.MenuScreenController"), std::pair(AutosaveText, "DXController.MenuScreenAutoSave") }) {
                if (choice->cls->name == dx::Name(Texts[row].choice)) {
                    vrlayout::openPage(game::vrnames::cls(page));
                    return;
                }
            }
            vrlayout::open(vrControlsScreen, vrPadUsed ? vrlayout::Gamepad : vrlayout::Motion);
        });
        vrcompletion::watchAwards();
        return vrOptionsScreen;
    }

    // Some mods bring a settings menu of their own. It gets the VR page in place of the keyboard's, as in the game's own, and the list of mods.
    static void extendModMenus(dx::UClass* vrPage, dx::UClass* modsPage)
    {
        const dx::UClass* own = dx::objects::findClass("DeusEx.MenuSettings");
        std::vector<dx::UClass*> menus;
        for (dx::UObject* object : dx::objects::all()) {
            dx::UClass* cls = dx::cast<dx::UClass>(object);
            if (cls && cls != own && cls->defaultObject && cls->isChildOf(own)) {
                menus.push_back(cls);
            }
        }
        const dx::Name buttons("buttonDefaults");
        const dx::Name labels(own->findProperty(dx::Name("NewButtonNames")) ? "NewButtonNames" : "ButtonNames");
        const size_t invoke = own->findProperty(buttons)->structType->findProperty(dx::Name("Invoke"))->offset;
        constexpr int most = 9;
        for (dx::UClass* cls : menus) {
            dx::UObject* menu = cls->defaultObject;
            const auto label = [&](int i) -> std::string& { return *reinterpret_cast<std::string*>(menu->propertyAddress(labels, i)); };
            label(0) = "VR";
            *reinterpret_cast<dx::UObject**>(menu->propertyAddress(buttons, 0) + invoke) = vrPage;
            int count = 0;
            while (count < most + 1 && !label(count).empty()) {
                count++;
            }
            if (count > 1 && count <= most) {
                dx::deusex::insertMenuButton(menu, count - 1, "Mods", modsPage);
            }
        }
    }

    // The list of mods is the last page of the settings menu.
    void VrPlay::addModsPage(dx::UClass* page)
    {
        dx::deusex::addModsToSettings(page);
        extendModMenus(vrOptionsScreen, page);
        // Machine God would enlarge its pages to the height of the picture, and they would not fit on the panel. Its own setting still can.
        dx::UClass* root = dx::objects::findClass("DXGCore.ModernRootWindow");
        if (root && root->findProperty(dx::Name("Scale"))) {
            for (dx::UObject* object : dx::objects::all()) {
                dx::UClass* cls = dx::cast<dx::UClass>(object);
                if (cls && cls->defaultObject && cls->isChildOf(root)) {
                    float& scale = *reinterpret_cast<float*>(cls->defaultObject->propertyAddress(dx::Name("Scale")));
                    scale = std::fmax(scale, 1.0f);
                }
            }
        }
    }

    void VrPlay::say(const std::string& words)
    {
        vrupdate::say(words);
    }

    // The question's own answer goes to this program. Every other box answers as the game wants.
    static bool* restartChosen = nullptr;
    static dx::UObject* restartBox = nullptr;
    static dx::UFunction* boxAnswer = nullptr;

    static void answerBox(dx::UObject* self, dx::Frame& stack, void*)
    {
        const int32_t button = dx::vm::get<int32_t>(stack);
        dx::vm::finish(stack);
        if (self == restartBox) {
            restartBox = nullptr;
            dx::vm::Call(dx::extension::rootWindow(), dx::Name("PopWindow")).run();
            *restartChosen = button == 0;
            return;
        }
        const uint32_t flags = boxAnswer->functionFlags;
        boxAnswer->functionFlags &= ~dx::FUNC_Native;
        dx::vm::Call(self, boxAnswer).i(button).run();
        boxAnswer->functionFlags = flags;
    }

    void VrPlay::askRestart()
    {
        const dx::UClass* box = dx::objects::findClass("DeusEx.MenuUIMessageBoxWindow");
        dx::UObject* root = dx::extension::rootWindow();
        dx::vm::Call ask(root, dx::Name("MessageBox"));
        dx::UFunction* answer = box ? box->findFunction(dx::Name("PostResult")) : nullptr;
        if (!answer || !ask.valid()) {
            say("Restart the game to change the mods");
            return;
        }
        if (!boxAnswer) {
            boxAnswer = answer;
            answer->functionFlags |= dx::FUNC_Native;
            answer->native = answerBox;
        }
        restartChosen = &vrRestarts;
        constexpr int32_t yesOrNo = 0;
        ask.s("Restart needed").s("The game must restart to change the mods. Progress that is not saved will be lost. Restart now?").i(yesOrNo).b(false).obj(root).run();
        const uint8_t* made = ask.returnValue();
        restartBox = made ? *reinterpret_cast<dx::UObject* const*>(made) : nullptr;
        SDL_Log("DeusExXR_VR: asks for a restart");
    }

    void VrPlay::localizeMenus(bool portuguese)
    {
        if (!vrOptionsScreen) {
            return;
        }
        setText(vrOptionsScreen->defaultObject, "Title", portuguese ? "Opções de VR" : "VR Options");
        setText(vrControlsScreen->defaultObject, "Title", portuguese ? "Controles" : "Controllers");
        // Its dead zones, curves and sensitivity do nothing for the headset's controllers.
        if (dx::UClass* sticks = game::vrnames::cls("DXController.MenuScreenController")) {
            setText(sticks->defaultObject, "Title", portuguese ? "Controle (só gamepad)" : "Controller (Gamepads Only)");
        }
        if (dx::UClass* window = game::vrnames::cls("DeusEx.MenuUIWindow")) {
            for (const char* name : { "btnLabelOK", "btnLabelCancel", "btnLabelPrevious", "btnLabelResetToDefaults" }) {
                const uint8_t* from = window->defaultObject->propertyAddress(dx::Name(name));
                for (dx::UClass* page : { vrOptionsScreen, vrControlsScreen }) {
                    uint8_t* to = page->defaultObject->propertyAddress(dx::Name(name));
                    if (from && to) {
                        *reinterpret_cast<std::string*>(to) = *reinterpret_cast<const std::string*>(from);
                    }
                }
            }
        }
        auto setValue = [&](size_t text, int index, const char* words) {
            setText(game::vrnames::cls(std::string("DeusEx.") + Texts[text].choice)->defaultObject, "enumText", words, index);
        };
        setValue(0, 0, portuguese ? "Mostrar" : "Show");
        setValue(0, 1, portuguese ? "Mostrar" : "Show");
        for (const size_t text : { SticksText, AutosaveText }) {
            setValue(text, 0, portuguese ? "Mostrar" : "Show");
            setValue(text, 1, portuguese ? "Mostrar" : "Show");
        }
#ifdef __ANDROID__
        setValue(7, 0, portuguese ? "Desl." : "Off");
        setValue(7, 1, portuguese ? "Baixa" : "Low");
        setValue(7, 2, portuguese ? "Média" : "Medium");
        setValue(7, 3, portuguese ? "Alta" : "High");
#endif
        setValue(ShownText, 0, portuguese ? "Controles do Visor" : "Motion Controllers");
        setValue(ShownText, 1, portuguese ? "Controle de Jogo" : "Game Controller");
        for (const Text& text : Texts) {
            dx::UClass* choice = game::vrnames::cls(std::string("DeusEx.") + text.choice);
            if (!choice) {
                continue;
            }
            setText(choice->defaultObject, "actionText", portuguese ? text.actionPt : text.action);
            setText(choice->defaultObject, "helpText", portuguese ? text.helpPt : text.help);
            if (choice->isChildOf(game::vrnames::cls("DeusEx.MenuChoice_DetailTextures"))) {
                setText(choice->defaultObject, "enumText", portuguese ? "Desl." : "Off", 0);
                setText(choice->defaultObject, "enumText", portuguese ? "Lig." : "On", 1);
            }
        }
    }
}

#include "game/vr_layout.h"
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
            { "MenuChoice_VRControlsShown", "Show |&Buttons of", "Mostrar |&Botões de",
                "You can play with either one. The game follows the one that you used last.",
                "Você pode jogar com qualquer um. O jogo segue o que você usou por último." },
        };

        constexpr size_t ShownText = std::size(Texts) - 1;
        constexpr const char* ModsChoice = "MenuChoice_VRMods";

        // Made for a phone or a monitor.
        constexpr const char* Hidden[] = {
            "MenuChoice_TouchOverlaysEnabled", "MenuChoice_TouchOverlayOpacity", "MenuChoice_TouchOverlayScale", "MenuChoice_TouchLookSensitivity",
            "MenuChoice_TouchLayout", "MenuChoice_TouchCompassAction", "MenuChoice_TouchSmartContext",
            "MenuChoice_GyroAimMode", "MenuChoice_GyroSensitivity", "MenuChoice_GyroAxisMode", "MenuChoice_GyroInvertY",
            // The head looks around, and a click always switches between crouching and standing.
            "MenuChoice_InvertMouse", "MenuChoice_MouseSensitivity", "MenuChoice_ToggleCrouch",
            // The vibration always goes to the headset's controllers.
            "MenuChoice_RumbleTarget",
            // The headset sets the pace itself.
            "MenuChoice_VSync",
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
            if (rows > OriginalRows && kept <= OriginalRows) {
                restorePage(page);
                rows = OriginalRows;
            }
            shortenPage(page, rows, kept + added);
        }

        void setDefault(const char* choice, int value)
        {
            if (dx::UClass* found = dx::objects::findClass(std::string("DeusEx.") + choice)) {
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
            dx::UClass* row = dx::objects::findClass("DeusEx.MenuChoice_DetailTextures");
            dx::UFunction* function = row ? row->findFunction(dx::Name("LoadSetting")) : nullptr;
            if (function && !loadSwitch) {
                loadSwitch = function;
                function->functionFlags |= dx::FUNC_Native;
                function->native = &onLoadSwitch;
            }
        }
    }

    // The game's own settings pages without what is no use in a headset, and the VR pages. Returns the one with the VR options.
    dx::UClass* VrPlay::addMenus(dx::UClass* gameplay, dx::UClass* graphics)
    {
        repairSwitches();
        hideRows(gameplay);
        hideRows(graphics);
        if (dx::UClass* controls = dx::objects::findClass("DeusEx.MenuScreenControls")) {
            hideRows(controls, 1);
            int row = 0;
            while (choiceAt(controls, row)) {
                row++;
            }
            // Two equal values, since a press goes to the next one. The setting only keeps the row happy.
            addEnumChoice(controls, row, Texts[0].choice, Texts[0].action, Texts[0].help, "VRControls", { "Show", "Show" }, 0);
        }
        // Restore Defaults returns to the VR preset.
        setDefault("MenuChoice_Anisotropy", 2);
        setDefault("MenuChoice_Trilinear", 1);
        setDefault("MenuChoice_Multisampling", 1);
        setDefault("MenuChoice_DetailDistance", 1);

        vrOptionsScreen = createScreen("MenuScreenVROptions", "VR Options");
        addSwitchChoice(vrOptionsScreen, 0, Texts[1].choice, Texts[1].action, Texts[1].help, vrgraphics::LeftHandedKey, false);
        addSwitchChoice(vrOptionsScreen, 1, Texts[2].choice, Texts[2].action, Texts[2].help, vrgraphics::EyeScopeKey, true);
        addSwitchChoice(vrOptionsScreen, 2, Texts[3].choice, Texts[3].action, Texts[3].help, vrgraphics::TwoHandedKey, true);
        addSwitchChoice(vrOptionsScreen, 3, Texts[4].choice, Texts[4].action, Texts[4].help, vrgraphics::EnhancementsKey, true);
        addSwitchChoice(vrOptionsScreen, 4, Texts[5].choice, Texts[5].action, Texts[5].help, vrgraphics::TrackerKey, false);
        addEnumChoice(vrOptionsScreen, 5, Texts[6].choice, Texts[6].action, Texts[6].help, "VRResolution", { "80%", "90%", "100%", "110%", "120%", "130%" }, vrgraphics::VrResolution);
#ifdef __ANDROID__
        // Players choose these in the PC headset software.
        addEnumChoice(vrOptionsScreen, 6, Texts[7].choice, Texts[7].action, Texts[7].help, "VRFoveation", { "Off", "Low", "Medium", "High" }, vrgraphics::StandardFoveation);
        addEnumChoice(vrOptionsScreen, 7, Texts[8].choice, Texts[8].action, Texts[8].help, "VRRefreshRate", { "72 Hz", "80 Hz", "90 Hz", "120 Hz" }, 0);
#endif
        shortenPage(vrOptionsScreen, OriginalRows, static_cast<int>(ShownText) - 1);

        vrControlsScreen = createScreen("MenuScreenVRControls", "Controllers");
        addEnumChoice(vrControlsScreen, 0, Texts[ShownText].choice, Texts[ShownText].action, Texts[ShownText].help, vrlayout::ShownKey, { "Motion Controllers", "Game Controller" }, 0);
        number(dx::objects::findClass(std::string("DeusEx.") + Texts[ShownText].choice)->defaultObject, "defaultInfoWidth") = 170;
        vrlayout::prepare(vrControlsScreen);
        vrwheel::prepare();
        // OpenDE-Android has a row that opens its editor for touch buttons. That one is hidden here, so this row can work the same way.
        dx::deusex::configureTouchEditorChoice(dx::objects::findClass(std::string("DeusEx.") + Texts[0].choice), [this](dx::UObject* choice) {
            if (choice->cls->name == dx::Name(ModsChoice)) {
                vrlayout::openPage(vrModsScreen);
                return;
            }
            vrlayout::open(vrControlsScreen, vrPadUsed ? vrlayout::Gamepad : vrlayout::Motion);
        });
        vrcompletion::watchAwards();
        return vrOptionsScreen;
    }

    // A mod such as Revision brings a settings menu of its own. It gets the VR page in place of the keyboard's, as in the game's own, and one for gamepads.
    static void extendModMenus(dx::UClass* vrPage)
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
            dx::UClass* sticks = dx::objects::findClass("DXController.MenuScreenController");
            if (sticks && count > 1 && count <= most) {
                dx::deusex::insertMenuButton(menu, count - 1, "Controller", sticks);
            }
        }
    }

    // The settings menu is full, so the mods are the last row of the VR options.
    void VrPlay::addModsPage(dx::UClass* page)
    {
        vrModsScreen = page;
        int row = 0;
        while (choiceAt(vrOptionsScreen, row)) {
            row++;
        }
        dx::UClass* choice = dx::objects::createSubclass(dx::objects::findClass(std::string("DeusEx.") + Texts[0].choice), dx::Name(ModsChoice));
        setText(choice->defaultObject, "actionText", "|&Mods");
        setText(choice->defaultObject, "helpText", "Lists the mods that were found, and turns them on and off.");
        choiceAt(vrOptionsScreen, row) = choice;
        restorePage(vrOptionsScreen);
        shortenPage(vrOptionsScreen, OriginalRows, row + 1);
        extendModMenus(vrOptionsScreen);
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

    void VrPlay::localizeMenus(bool portuguese)
    {
        if (!vrOptionsScreen) {
            return;
        }
        setText(vrOptionsScreen->defaultObject, "Title", portuguese ? "Opções de VR" : "VR Options");
        setText(vrControlsScreen->defaultObject, "Title", portuguese ? "Controles" : "Controllers");
        // Its dead zones, curves and sensitivity do nothing for the headset's controllers.
        if (dx::UClass* sticks = dx::objects::findClass("DXController.MenuScreenController")) {
            setText(sticks->defaultObject, "Title", portuguese ? "Controle (só gamepad)" : "Controller (Gamepads Only)");
        }
        if (dx::UClass* window = dx::objects::findClass("DeusEx.MenuUIWindow")) {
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
            setText(dx::objects::findClass(std::string("DeusEx.") + Texts[text].choice)->defaultObject, "enumText", words, index);
        };
        setValue(0, 0, portuguese ? "Mostrar" : "Show");
        setValue(0, 1, portuguese ? "Mostrar" : "Show");
#ifdef __ANDROID__
        setValue(7, 0, portuguese ? "Desl." : "Off");
        setValue(7, 1, portuguese ? "Baixa" : "Low");
        setValue(7, 2, portuguese ? "Média" : "Medium");
        setValue(7, 3, portuguese ? "Alta" : "High");
#endif
        setValue(ShownText, 0, portuguese ? "Controles do Visor" : "Motion Controllers");
        setValue(ShownText, 1, portuguese ? "Controle de Jogo" : "Game Controller");
        if (vrModsScreen) {
            dx::UObject* mods = dx::objects::findClass(std::string("DeusEx.") + ModsChoice)->defaultObject;
            for (int i = 0; i < 2; i++) {
                setText(mods, "enumText", portuguese ? "Mostrar" : "Show", i);
            }
            setText(mods, "helpText", portuguese ? "Liga e desliga os mods da pasta mods do jogo." : "Turns the mods in the game's mods folder on and off.");
        }
        for (const Text& text : Texts) {
            dx::UClass* choice = dx::objects::findClass(std::string("DeusEx.") + text.choice);
            if (!choice) {
                continue;
            }
            setText(choice->defaultObject, "actionText", portuguese ? text.actionPt : text.action);
            setText(choice->defaultObject, "helpText", portuguese ? text.helpPt : text.help);
            if (choice->isChildOf(dx::objects::findClass("DeusEx.MenuChoice_DetailTextures"))) {
                setText(choice->defaultObject, "enumText", portuguese ? "Desl." : "Off", 0);
                setText(choice->defaultObject, "enumText", portuguese ? "Lig." : "On", 1);
            }
        }
    }
}

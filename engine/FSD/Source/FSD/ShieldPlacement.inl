// Apply Centered Power Attack Cooldown's saved layout before the first native cooldown.

// The installed mod owns this class and all its settings.
constexpr TCHAR ConfigPath[] = TEXT("/Game/CenterCooldown/UI/ITM_ConfigWidget");

// Declare only the public widget contract for the editor. Never ship this fixture.
UClass* MakeCenteredConfigType()
{
    auto* Config = Make(ConfigPath, UUserWidget::StaticClass());
    Member(Config, TEXT("Cooldown Slot"), K2::PC_Object, UCanvasPanelSlot::StaticClass());
    Member(Config, TEXT("DiskSave"), K2::PC_Object, USaveGame::StaticClass());
    auto* Entry = Function(Config, TEXT("Initialize Widget"));
    Input(Entry, TEXT("Panel Slot"), K2::PC_Object, UPanelSlot::StaticClass());
    auto* Result = Node<UK2Node_FunctionResult>(Entry->GetGraph());
    Result->AllocateDefaultPins();
    Result->CreateUserDefinedPin(TEXT("Canvas Panel Slot"), Type(K2::PC_Object, UCanvasPanelSlot::StaticClass()), EGPD_Input);
    Wire(Then(Entry), Result, TEXT("execute"));
    Compile(Config, true);
    return Config->GeneratedClass;
}

// Run once on creation without adding a visible widget or changing the other mod's save.
void MakePlacementBridge(const StockClasses& Stock)
{
    auto* Config = MakeCenteredConfigType();
    auto* Bridge = Make(PlacementPath, UUserWidget::StaticClass());
    MakePanelLookup(Bridge, Stock, true);
    Compile(Bridge);
    auto* Graph = FBlueprintEditorUtils::FindEventGraph(Bridge);
    auto* Event = Node<UK2Node_Event>(Graph);
    Event->EventReference.SetExternalMember(TEXT("OnInitialized"), UUserWidget::StaticClass());
    Event->bOverrideFunction = true;
    Event->AllocateDefaultPins();
    auto* Lookup = Call(Graph, Bridge->GeneratedClass, TEXT("FindCooldownManager"), Then(Event));
    auto* Manager = Pin(Lookup, TEXT("Value"));
    auto* HasManager = Branch(Graph, Then(Lookup), Valid(Graph, Manager));
    auto* Slot = CastTo(Graph, Read(Graph, UWidget::StaticClass(), TEXT("Slot"), Manager), UCanvasPanelSlot::StaticClass());
    auto* HasSlot = Branch(Graph, Then(HasManager), Valid(Graph, Slot));
    // The settings page exists offscreen even when the player has not opened Mod Hub.
    auto* Find = Call(Graph, UWidgetBlueprintLibrary::StaticClass(), TEXT("GetAllWidgetsOfClass"), Then(HasSlot));
    Pin(Find, TEXT("WidgetClass"))->DefaultObject = Config;
    Find->PinDefaultValueChanged(Pin(Find, TEXT("WidgetClass")));
    Pin(Find, TEXT("TopLevelOnly"))->DefaultValue = TEXT("false");
    auto* Widgets = Pin(Find, TEXT("FoundWidgets"));
    auto* Last = Node<UK2Node_CallArrayFunction>(Graph);
    Last->SetFromFunction(UKismetArrayLibrary::StaticClass()->FindFunctionByName(TEXT("Array_LastIndex")));
    Last->AllocateDefaultPins();
    Wire(Widgets, Last, TEXT("TargetArray"));
    auto* Found = Branch(Graph, Then(Find), Math(Graph, TEXT("Greater_IntInt"), Out(Last), nullptr, TEXT("-1")));
    auto* Get = Node<UK2Node_GetArrayItem>(Graph);
    Get->AllocateDefaultPins();
    Wire(Widgets, Get->GetTargetArrayPin());
    Wire(Out(Last), Get->GetIndexPin());
    auto* Page = CastTo(Graph, Get->GetResultPin(), Config);
    auto* Loaded = Branch(Graph, Then(Found), Valid(Graph, Read(Graph, Config, TEXT("DiskSave"), Page)));
    auto* Placed = Branch(Graph, Then(Loaded), Math(Graph, TEXT("EqualEqual_ObjectObject"),
        Read(Graph, Config, TEXT("Cooldown Slot"), Page), Slot));
    // Hand back the actual slot so later drags continue to affect the shared column.
    auto* Init = Call(Graph, Config, TEXT("Initialize Widget"), Pin(Placed, TEXT("else")), Page);
    Wire(Slot, Init, TEXT("Panel Slot"));
    auto* Set = Node<UK2Node_VariableSet>(Graph);
    Set->VariableReference.SetExternalMember(TEXT("Cooldown Slot"), Config);
    Set->AllocateDefaultPins();
    Wire(Then(Init), Set, TEXT("execute"));
    Wire(Page, Set, TEXT("self"));
    Wire(Pin(Init, TEXT("Canvas Panel Slot")), Set, TEXT("Cooldown Slot"));
    Compile(Bridge, true);
}

// Build a class path as data so the main HUD never imports the optional mod.
UEdGraphPin* SoftWidgetClass(UEdGraph* Graph, const TCHAR* Package)
{
    auto* Path = Call(Graph, System::StaticClass(), TEXT("MakeSoftClassPath"));
    Pin(Path, TEXT("PathString"))->DefaultValue = FString(Package) + TEXT(".") +
        FPackageName::GetLongPackageAssetName(Package) + TEXT("_C");
    auto* Ref = Call(Graph, System::StaticClass(), TEXT("Conv_SoftClassPathToSoftClassRef"));
    Wire(Out(Path), Ref, TEXT("SoftClassPath"));
    return Out(Ref);
}

// Only load the typed bridge if CenterCooldown has already loaded its config class.
void MakePlacementRequest(UBlueprint* Blueprint)
{
    auto* Entry = Function(Blueprint, TEXT("TryCenteredPlacement"));
    auto* Graph = Entry->GetGraph();
    auto* Resolve = Call(Graph, System::StaticClass(), TEXT("Conv_SoftClassReferenceToClass"));
    Wire(SoftWidgetClass(Graph, ConfigPath), Resolve, TEXT("SoftClass"));
    auto* ValidClass = Call(Graph, System::StaticClass(), TEXT("IsValidClass"));
    Wire(Out(Resolve), ValidClass, TEXT("Class"));
    auto* Installed = Branch(Graph, Then(Entry), Out(ValidClass));
    auto* Load = Call(Graph, System::StaticClass(), TEXT("LoadClassAsset_Blocking"), Then(Installed));
    Wire(SoftWidgetClass(Graph, PlacementPath), Load, TEXT("AssetClass"));
    auto* Class = Node<UK2Node_ClassDynamicCast>(Graph);
    Class->TargetType = UUserWidget::StaticClass();
    Class->SetPurity(true);
    Class->AllocateDefaultPins();
    Wire(Out(Load), Class, TEXT("Class"));
    auto* Available = Branch(Graph, Then(Load), Pin(Class, TEXT("bSuccess")));
    auto* Create = Call(Graph, UWidgetBlueprintLibrary::StaticClass(), TEXT("Create"), Then(Available));
    Wire(Class->GetCastResultPin(), Create, TEXT("WidgetType"));
    Wire(Out(Call(Graph, Gameplay::StaticClass(), TEXT("GetPlayerController"))), Create, TEXT("OwningPlayer"));
}

// Generate the local shield sampler and insert its icon in the stock cooldown column.

// Read world seconds so the visible lifetime follows pause and time dilation.
UEdGraphPin* WorldTime(UEdGraph* Graph)
{
    return Out(Call(Graph, Gameplay::StaticClass(), TEXT("GetTimeSeconds")));
}

// Read the current player's shield even when another item is equipped.
void MakeItemLookup(UBlueprint* Blueprint)
{
    auto* Entry = Function(Blueprint, TEXT("FindShieldItem"));
    auto* Graph = Entry->GetGraph();
    auto* Pawn = CastTo(Graph, Out(Call(Graph, Gameplay::StaticClass(), TEXT("GetPlayerCharacter"))),
        APlayerCharacter::StaticClass());
    auto* HasPawn = Branch(Graph, Then(Entry), Valid(Graph, Pawn));
    auto* Inventory = Read(Graph, APlayerCharacter::StaticClass(), TEXT("InventoryComponent"), Pawn);
    auto* HasInventory = Branch(Graph, Then(HasPawn), Valid(Graph, Inventory));
    auto* Item = Call(Graph, UInventoryComponent::StaticClass(), TEXT("GetItem"), nullptr, Inventory);
    Pin(Item, TEXT("Category"))->DefaultValue = TEXT("ClassTool");
    Return(Graph, Then(HasInventory), K2::PC_Object, AShieldGeneratorItem::StaticClass(),
        CastTo(Graph, Out(Item), AShieldGeneratorItem::StaticClass()));
    Return(Graph, Pin(HasPawn, TEXT("else")), K2::PC_Object, AShieldGeneratorItem::StaticClass());
    Return(Graph, Pin(HasInventory, TEXT("else")), K2::PC_Object, AShieldGeneratorItem::StaticClass());
}

// The spawned actor reports base duration on some guests. Resolve the actual local loadout.
void MakeDurationLookup(UBlueprint* Blueprint)
{
    auto* ItemClass = Make(ItemPath, AShieldGeneratorItem::StaticClass());
    Compile(ItemClass, true);
    auto* Entry = Function(Blueprint, TEXT("ReadShieldDuration"));
    auto* Graph = Entry->GetGraph();
    auto* Pawn = CastTo(Graph, Out(Call(Graph, Gameplay::StaticClass(), TEXT("GetPlayerCharacter"))),
        APlayerCharacter::StaticClass());
    auto* HasPawn = Branch(Graph, Then(Entry), Valid(Graph, Pawn));
    auto* State = Out(Call(Graph, APlayerCharacter::StaticClass(), TEXT("GetPlayerState"), nullptr, Pawn));
    auto* Character = Read(Graph, APlayerCharacter::StaticClass(), TEXT("characterID"), Pawn);
    auto* HasLoadout = Branch(Graph, Then(HasPawn), Math(Graph, TEXT("BooleanAND"), Valid(Graph, State), Valid(Graph, Character)));

    UEdGraphPin* Bonuses[2];
    int32 Index = 0;
    for (const TCHAR* Path : DurationUpgradePaths)
    {
        auto* Upgrade = NewObject<UItemUpgrade>(CreatePackage(Path),
            FName(*FPackageName::GetLongPackageAssetName(Path)), RF_Public | RF_Standalone);
        Save(Upgrade);
        auto* Equipped = Call(Graph, UUpgradableGearComponent::StaticClass(), TEXT("GetIsItemUpgradeEquipped"));
        Pin(Equipped, TEXT("itemClass"))->DefaultObject = ItemClass->GeneratedClass;
        Pin(Equipped, TEXT("ItemUpgrade"))->DefaultObject = Upgrade;
        Wire(State, Equipped, TEXT("Player"));
        Wire(Character, Equipped, TEXT("characterID"));
        auto* Select = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("SelectFloat"));
        Pin(Select, TEXT("A"))->DefaultValue = DurationPerUpgrade;
        Pin(Select, TEXT("B"))->DefaultValue = TEXT("0.0");
        Wire(Out(Equipped), Select, TEXT("bPickA"));
        Bonuses[Index++] = Out(Select);
    }
    auto* Bonus = Math(Graph, TEXT("Add_FloatFloat"), Bonuses[0], Bonuses[1]);
    Return(Graph, Then(HasLoadout), K2::PC_Float, nullptr, Math(Graph, TEXT("Add_FloatFloat"), Bonus, nullptr, BaseDuration));
    Return(Graph, Pin(HasPawn, TEXT("else")), K2::PC_Float, nullptr, nullptr, BaseDuration);
    Return(Graph, Pin(HasLoadout, TEXT("else")), K2::PC_Float, nullptr, nullptr, BaseDuration);
}

// Scope projectile and return-mover searches to the local pawn's original instigator.
void MakeOwnedActorLookup(UBlueprint* Blueprint, const TCHAR* Name, UClass* Class)
{
    auto* Entry = Function(Blueprint, Name);
    auto* Graph = Entry->GetGraph();
    auto* Find = Call(Graph, Gameplay::StaticClass(), TEXT("GetAllActorsOfClass"), Then(Entry));
    auto* ActorClass = Pin(Find, TEXT("ActorClass"));
    ActorClass->DefaultObject = Class;
    Find->PinDefaultValueChanged(ActorClass);
    auto* Actors = Pin(Find, TEXT("OutActors"));
    auto* Index = Read(Graph, nullptr, TEXT("SearchIndex"));
    auto* Length = Node<UK2Node_CallArrayFunction>(Graph);
    Length->SetFromFunction(UKismetArrayLibrary::StaticClass()->FindFunctionByName(TEXT("Array_Length")));
    Length->AllocateDefaultPins();
    Wire(Actors, Length, TEXT("TargetArray"));
    auto* More = Branch(Graph, Store(Graph, Then(Find), TEXT("SearchIndex"), nullptr, TEXT("0")),
        Math(Graph, TEXT("Less_IntInt"), Index, Out(Length)));
    auto* Get = Node<UK2Node_GetArrayItem>(Graph);
    Get->AllocateDefaultPins();
    Wire(Actors, Get->GetTargetArrayPin());
    Wire(Index, Get->GetIndexPin());
    auto* Actor = Get->GetResultPin();
    auto* Owner = Out(Call(Graph, AActor::StaticClass(), TEXT("GetInstigator"), nullptr, Actor));
    auto* Pawn = Out(Call(Graph, Gameplay::StaticClass(), TEXT("GetPlayerPawn")));
    auto* Mine = Branch(Graph, Then(More), Math(Graph, TEXT("EqualEqual_ObjectObject"), Owner, Pawn));
    Return(Graph, Then(Mine), K2::PC_Object, Class, CastTo(Graph, Actor, Class));
    Return(Graph, Pin(More, TEXT("else")), K2::PC_Object, Class);
    auto* Next = Store(Graph, Pin(Mine, TEXT("else")), TEXT("SearchIndex"),
        Math(Graph, TEXT("Add_IntInt"), Index, nullptr, TEXT("1")));
    Wire(Next, More, TEXT("execute"));
}

// Resolve the live manager or its icon column after the local HUD has constructed.
void MakePanelLookup(UBlueprint* Blueprint, const StockClasses& Stock, bool ManagerOnly = false)
{
    auto* Entry = Function(Blueprint, ManagerOnly ? TEXT("FindCooldownManager") : TEXT("FindCooldownColumn"));
    auto* Graph = Entry->GetGraph();
    auto* Controller = Out(Call(Graph, Gameplay::StaticClass(), TEXT("GetPlayerController")));
    auto* HasController = Branch(Graph, Then(Entry), Valid(Graph, Controller));
    auto* Hud = CastTo(Graph, Out(Call(Graph, APlayerController::StaticClass(), TEXT("GetHUD"), nullptr, Controller)),
        AFSDHUD::StaticClass());
    auto* HasHud = Branch(Graph, Then(HasController), Valid(Graph, Hud));
    auto* Main = CastTo(Graph, Out(Call(Graph, AFSDHUD::StaticClass(), TEXT("GetHUDWidget"), nullptr, Hud)), Stock.MainHud);
    auto* HasMain = Branch(Graph, Then(HasHud), Valid(Graph, Main));
    auto* Manager = Read(Graph, Stock.MainHud, TEXT("CoolDownManager"), Main);
    auto* HasManager = Branch(Graph, Then(HasMain), Valid(Graph, Manager));
    auto* ResultClass = ManagerOnly ? Stock.Manager : UVerticalBox::StaticClass();
    Return(Graph, Then(HasManager), K2::PC_Object, ResultClass,
        ManagerOnly ? Manager : Read(Graph, Stock.Manager, TEXT("IconBox"), Manager));
    for (auto* Missing : {HasController, HasHud, HasMain, HasManager})
        Return(Graph, Pin(Missing, TEXT("else")), K2::PC_Object, ResultClass);
}

#include "ShieldPlacement.inl"

// Collapse the custom icon whenever the stock recharge takes over.
void MakeHide(UBlueprint* Blueprint)
{
    auto* Entry = Function(Blueprint, TEXT("HideShieldIcon"));
    auto* Graph = Entry->GetGraph();
    auto* Widget = Read(Graph, nullptr, TEXT("ShieldIcon"));
    auto* HasWidget = Branch(Graph, Then(Entry), Valid(Graph, Widget));
    auto* Hide = Call(Graph, UWidget::StaticClass(), TEXT("SetVisibility"), Then(HasWidget), Widget);
    Pin(Hide, TEXT("InVisibility"))->DefaultValue = TEXT("Collapsed");
}

// Attach a stock icon and drive the progress and foreground of its original material.
void MakeShow(UBlueprint* Blueprint, UClass* WidgetClass, UClass* CooldownClass, UTexture2D* Glyph)
{
    auto* Entry = Function(Blueprint, TEXT("ShowShieldIcon"));
    auto* Graph = Entry->GetGraph();
    auto* Fraction = Input(Entry, TEXT("Fraction"), K2::PC_Float);
    auto* Active = Input(Entry, TEXT("Active"), K2::PC_Boolean);
    auto* Ready = Input(Entry, TEXT("Ready"), K2::PC_Boolean);
    auto* Depleted = Input(Entry, TEXT("Depleted"), K2::PC_Boolean);
    auto* Lookup = Call(Graph, Blueprint->GeneratedClass, TEXT("FindCooldownColumn"), Then(Entry));
    auto* Column = Pin(Lookup, TEXT("Value"));
    auto* HasColumn = Branch(Graph, Then(Lookup), Valid(Graph, Column));
    auto* Widget = Read(Graph, nullptr, TEXT("ShieldIcon"));
    auto* HasWidget = Branch(Graph, Then(HasColumn), Valid(Graph, Widget));
    const auto CreateWidget = [&](UEdGraphPin* Exec, UClass* Class) {
        auto* Create = Call(Graph, UWidgetBlueprintLibrary::StaticClass(), TEXT("Create"), Exec);
        auto* ClassPin = Pin(Create, TEXT("WidgetType"));
        ClassPin->DefaultObject = Class;
        Create->PinDefaultValueChanged(ClassPin);
        Wire(Out(Call(Graph, Gameplay::StaticClass(), TEXT("GetPlayerController"))), Create, TEXT("OwningPlayer"));
        return Create;
    };
    auto* Create = CreateWidget(Pin(HasWidget, TEXT("else")), WidgetClass);
    auto* Created = CastTo(Graph, Out(Create), WidgetClass);
    auto* CreatedOK = Branch(Graph, Then(Create), Valid(Graph, Created));
    auto* CreateCooldown = CreateWidget(Then(CreatedOK), CooldownClass);
    auto* CreatedCooldown = CastTo(Graph, Out(CreateCooldown), CooldownClass);
    auto* CooldownOK = Branch(Graph, Then(CreateCooldown), Valid(Graph, CreatedCooldown));
    auto* StoreWidget = Store(Graph, Then(CooldownOK), TEXT("ShieldIcon"), Created);
    auto* StoreCooldown = Store(Graph, StoreWidget, TEXT("StockIcon"), CreatedCooldown);
    auto* Slot = Read(Graph, WidgetClass, TEXT("ShieldSlot"), Widget);
    auto* SetContent = Call(Graph, UContentWidget::StaticClass(), TEXT("SetContent"), StoreCooldown, Slot);
    Wire(CreatedCooldown, SetContent, TEXT("Content"));
    auto* Parent = Out(Call(Graph, UWidget::StaticClass(), TEXT("GetParent"), nullptr, Widget));
    auto* Attached = Branch(Graph, Then(HasWidget), Math(Graph, TEXT("EqualEqual_ObjectObject"), Parent, Column));
    auto* Add = Call(Graph, UVerticalBox::StaticClass(), TEXT("AddChildToVerticalBox"), Then(SetContent), Column);
    Wire(Pin(Attached, TEXT("else")), Add, TEXT("execute"));
    Wire(Widget, Add, TEXT("Content"));
    // The stock manager reverses the vertical layout and flips its individual widgets back.
    auto* Flip = Call(Graph, UWidget::StaticClass(), TEXT("SetRenderScale"), Then(Add), Widget);
    Pin(Flip, TEXT("Scale"))->DefaultValue = TEXT("(X=1.0,Y=-1.0)");
    auto* Pad = Call(Graph, UVerticalBoxSlot::StaticClass(), TEXT("SetPadding"), Then(Flip), Out(Add));
    Pin(Pad, TEXT("InPadding"))->DefaultValue = TEXT("(Top=5.0,Bottom=5.0)");
    auto* Place = Call(Graph, Blueprint->GeneratedClass, TEXT("TryCenteredPlacement"), Then(Pad));
    auto* Show = Call(Graph, UWidget::StaticClass(), TEXT("SetVisibility"), Then(Place), Widget);
    Wire(Then(Attached), Show, TEXT("execute"));
    Pin(Show, TEXT("InVisibility"))->DefaultValue = TEXT("HitTestInvisible");

    auto* Cooldown = Read(Graph, nullptr, TEXT("StockIcon"));
    auto* ShowCooldown = Call(Graph, UWidget::StaticClass(), TEXT("SetVisibility"), Then(Show), Cooldown);
    Pin(ShowCooldown, TEXT("InVisibility"))->DefaultValue = TEXT("HitTestInvisible");
    auto* Material = Read(Graph, CooldownClass, TEXT("ProgressMaterial"), Cooldown);
    auto* HasMaterial = Branch(Graph, Then(ShowCooldown), Valid(Graph, Material));
    auto* SetImage = Call(Graph, UMaterialInstanceDynamic::StaticClass(), TEXT("SetTextureParameterValue"), Then(HasMaterial), Material);
    Pin(SetImage, TEXT("ParameterName"))->DefaultValue = TEXT("Image");
    Pin(SetImage, TEXT("Value"))->DefaultObject = Glyph;
    auto* SetProgress = Call(Graph, UMaterialInstanceDynamic::StaticClass(), TEXT("SetScalarParameterValue"), Then(SetImage), Material);
    Pin(SetProgress, TEXT("ParameterName"))->DefaultValue = TEXT("Progress");
    Wire(Fraction, SetProgress, TEXT("Value"));

    // The ready trough uses the native full-charge tint exactly.
    auto* StockFill = Read(Graph, CooldownClass, TEXT("FillTint"), Cooldown);
    auto* Phase = Math(Graph, TEXT("Multiply_FloatFloat"), WorldTime(Graph), nullptr, ReadyRadiansPerSecond);
    auto* Wave = Math(Graph, TEXT("Add_FloatFloat"), Math(Graph, TEXT("Sin"), Phase), nullptr, TEXT("1.0"));
    auto* Offset = Math(Graph, TEXT("Multiply_FloatFloat"), Wave, nullptr, ReadyGainHalfRange);
    auto* Gain = Math(Graph, TEXT("Add_FloatFloat"), Offset, nullptr, TEXT("1.0"));
    auto* Pulse = Math(Graph, TEXT("Multiply_LinearColorFloat"), StockFill, Gain);
    auto* IdleTint = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("SelectColor"));
    Pin(IdleTint, TEXT("A"))->DefaultValue = DepletedTint;
    Wire(StockFill, IdleTint, TEXT("B"));
    Wire(Depleted, IdleTint, TEXT("bPickA"));
    auto* RestingTint = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("SelectColor"));
    Wire(Pulse, RestingTint, TEXT("A"));
    Wire(Out(IdleTint), RestingTint, TEXT("B"));
    Wire(Ready, RestingTint, TEXT("bPickA"));

    auto* Tint = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("SelectColor"));
    Pin(Tint, TEXT("A"))->DefaultValue = ActiveTint;
    Wire(Out(RestingTint), Tint, TEXT("B"));
    Wire(Active, Tint, TEXT("bPickA"));
    auto* SetTint = Call(Graph, UMaterialInstanceDynamic::StaticClass(), TEXT("SetVectorParameterValue"), Then(SetProgress), Material);
    Pin(SetTint, TEXT("ParameterName"))->DefaultValue = TEXT("FillTint");
    Wire(Out(Tint), SetTint, TEXT("Value"));

    // Only change playback on transitions. Restarting every sample would freeze the pulse.
    auto* Warning = Read(Graph, WidgetClass, WarningName, Widget);
    auto* Playing = Call(Graph, UUserWidget::StaticClass(), TEXT("IsAnimationPlaying"), nullptr, Widget);
    Wire(Warning, Playing, TEXT("InAnimation"));
    auto* Changed = Branch(Graph, Then(SetTint), Math(Graph, TEXT("NotEqual_BoolBool"), Depleted, Out(Playing)));
    auto* Start = Branch(Graph, Then(Changed), Depleted);
    auto* Play = Call(Graph, UUserWidget::StaticClass(), TEXT("PlayAnimation"), Then(Start), Widget);
    Wire(Warning, Play, TEXT("InAnimation"));
    Pin(Play, TEXT("NumLoopsToPlay"))->DefaultValue = TEXT("0");
    Pin(Play, TEXT("bRestoreState"))->DefaultValue = TEXT("true");
    auto* Stop = Call(Graph, UUserWidget::StaticClass(), TEXT("StopAnimation"), Pin(Start, TEXT("else")), Widget);
    Wire(Warning, Stop, TEXT("InAnimation"));
}

// Keep active, returning and native charging ahead of the depleted state.
void MakeSample(UBlueprint* Blueprint, const StockClasses& Stock)
{
    auto* Entry = Function(Blueprint, TEXT("SampleShield"));
    auto* Graph = Entry->GetGraph();
    auto* Lookup = Call(Graph, Blueprint->GeneratedClass, TEXT("FindShieldItem"), Then(Entry));
    auto* Item = Pin(Lookup, TEXT("Value"));
    auto* HasItem = Branch(Graph, Then(Lookup), Valid(Graph, Item));
    auto* LookupBubble = Call(Graph, Blueprint->GeneratedClass, TEXT("FindOwnedShield"), Then(HasItem));
    auto* Bubble = Pin(LookupBubble, TEXT("Value"));
    auto* HasBubble = Branch(Graph, Then(LookupBubble), Valid(Graph, Bubble));
    auto* Active = Branch(Graph, Then(HasBubble), Read(Graph, Stock.Bubble, TEXT("ShieldActive"), Bubble));
    auto* Changed = Branch(Graph, Then(Active), Math(Graph, TEXT("NotEqual_ObjectObject"),
        Bubble, Read(Graph, nullptr, TEXT("TimedBubble"))));
    auto* Track = Store(Graph, Then(Changed), TEXT("TimedBubble"), Bubble);
    auto* ReadLoadout = Call(Graph, Blueprint->GeneratedClass, TEXT("ReadShieldDuration"), Track);
    auto* ActorDuration = Read(Graph, AShieldGeneratorActor::StaticClass(), TEXT("GeneratorLifetime"), Bubble);
    auto* KeepDuration = Store(Graph, Then(ReadLoadout), TEXT("ShieldDuration"),
        Math(Graph, TEXT("FMax"), Pin(ReadLoadout, TEXT("Value")), ActorDuration));
    auto* Duration = Read(Graph, nullptr, TEXT("ShieldDuration"));
    auto* Start = Store(Graph, KeepDuration, TEXT("ShieldDeadline"), Math(Graph, TEXT("Add_FloatFloat"), WorldTime(Graph), Duration));
    auto* Remaining = Math(Graph, TEXT("Subtract_FloatFloat"), Read(Graph, nullptr, TEXT("ShieldDeadline")), WorldTime(Graph));
    auto* Fraction = Math(Graph, TEXT("Divide_FloatFloat"), Remaining, Duration);
    auto* Clamp = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("FClamp"));
    Wire(Fraction, Clamp, TEXT("Value"));
    Pin(Clamp, TEXT("Min"))->DefaultValue = TEXT("0.0");
    Pin(Clamp, TEXT("Max"))->DefaultValue = TEXT("1.0");
    auto* ActiveIcon = Call(Graph, Blueprint->GeneratedClass, TEXT("ShowShieldIcon"), Start);
    Wire(Pin(Changed, TEXT("else")), ActiveIcon, TEXT("execute"));
    Wire(Out(Clamp), ActiveIcon, TEXT("Fraction"));
    Pin(ActiveIcon, TEXT("Active"))->DefaultValue = TEXT("true");

    auto* IsCharging = Out(Call(Graph, AShieldGeneratorItem::StaticClass(), TEXT("GetIsRecharging"), nullptr, Item));
    auto* Reset = Store(Graph, Pin(Active, TEXT("else")), TEXT("TimedBubble"));
    Wire(Pin(HasBubble, TEXT("else")), Reset->GetOwningNode(), TEXT("execute"));
    auto* Charging = Branch(Graph, Reset, IsCharging);
    auto* Charge = Read(Graph, AShieldGeneratorItem::StaticClass(), TEXT("ChargeCapacity"), Item);
    auto* Carry = Read(Graph, AShieldGeneratorItem::StaticClass(), TEXT("CarryCapacity"), Item);
    auto* HasCapacity = Branch(Graph, Pin(Charging, TEXT("else")), Math(Graph, TEXT("BooleanAND"), Valid(Graph, Charge), Valid(Graph, Carry)));
    const auto Available = [&](UEdGraphPin* Capacity) {
        return Math(Graph, TEXT("Greater_IntInt"),
            Out(Call(Graph, UCapacityBasedItemAggregator::StaticClass(), TEXT("GetCurrentAmount"), nullptr, Capacity)), nullptr, TEXT("0"));
    };
    auto* Ready = Branch(Graph, Then(HasCapacity), Math(Graph, TEXT("BooleanAND"), Available(Charge), Available(Carry)));
    auto* ReadyIcon = Call(Graph, Blueprint->GeneratedClass, TEXT("ShowShieldIcon"), Then(Ready));
    Pin(ReadyIcon, TEXT("Fraction"))->DefaultValue = TEXT("1.0");
    Pin(ReadyIcon, TEXT("Ready"))->DefaultValue = TEXT("true");
    auto* Mover = Call(Graph, Blueprint->GeneratedClass, TEXT("FindReturningShield"), Pin(Ready, TEXT("else")));
    // Keep zero through the short gap between the bubble ending and the mover appearing.
    auto* InFlight = Branch(Graph, Then(Mover), Math(Graph, TEXT("BooleanOR"), Available(Charge),
        Math(Graph, TEXT("BooleanOR"), Valid(Graph, Bubble), Valid(Graph, Pin(Mover, TEXT("Value"))))));
    auto* EmptyIcon = Call(Graph, Blueprint->GeneratedClass, TEXT("ShowShieldIcon"), Then(InFlight));
    Pin(EmptyIcon, TEXT("Fraction"))->DefaultValue = TEXT("0.0");
    // Full progress applies the red foreground to the entire stock glyph.
    auto* DepletedIcon = Call(Graph, Blueprint->GeneratedClass, TEXT("ShowShieldIcon"), Pin(InFlight, TEXT("else")));
    Pin(DepletedIcon, TEXT("Fraction"))->DefaultValue = TEXT("1.0");
    Pin(DepletedIcon, TEXT("Depleted"))->DefaultValue = TEXT("true");
    auto* Hide = Call(Graph, Blueprint->GeneratedClass, TEXT("HideShieldIcon"), Pin(HasItem, TEXT("else")));
    for (auto* Path : {Then(Charging), Pin(HasCapacity, TEXT("else"))})
        Wire(Path, Hide, TEXT("execute"));
}

// Tick from the local loader actor and detach our widget when the mission ends.
void MakeLifecycle(UBlueprint* Blueprint)
{
    auto* Graph = FBlueprintEditorUtils::FindEventGraph(Blueprint);
    const auto Event = [&](const TCHAR* Name) {
        auto* Item = Node<UK2Node_Event>(Graph);
        Item->EventReference.SetExternalMember(Name, AActor::StaticClass());
        Item->bOverrideFunction = true;
        Item->AllocateDefaultPins();
        return Then(Item);
    };
    auto* Self = Node<UK2Node_Self>(Graph);
    Self->AllocateDefaultPins();
    auto* Timer = Call(Graph, System::StaticClass(), TEXT("K2_SetTimer"), Event(TEXT("ReceiveBeginPlay")));
    Wire(Pin(Self, TEXT("self")), Timer, TEXT("Object"));
    Pin(Timer, TEXT("FunctionName"))->DefaultValue = TEXT("SampleShield");
    Pin(Timer, TEXT("Time"))->DefaultValue = SampleInterval;
    Pin(Timer, TEXT("bLooping"))->DefaultValue = TEXT("true");
    auto* Widget = Read(Graph, nullptr, TEXT("ShieldIcon"));
    auto* HasWidget = Branch(Graph, Event(TEXT("ReceiveEndPlay")), Valid(Graph, Widget));
    Call(Graph, UWidget::StaticClass(), TEXT("RemoveFromParent"), Then(HasWidget), Widget);
}

// Assemble the loader Blueprint with no replicated state.
void MakeController(const StockClasses& Stock, UClass* WidgetClass, UTexture2D* Glyph)
{
    auto* Blueprint = Make(CavePath, AActor::StaticClass());
    Member(Blueprint, TEXT("ShieldIcon"), K2::PC_Object, WidgetClass);
    Member(Blueprint, TEXT("StockIcon"), K2::PC_Object, Stock.Cooldown);
    Member(Blueprint, TEXT("TimedBubble"), K2::PC_Object, AShieldGeneratorActor::StaticClass());
    Member(Blueprint, TEXT("ShieldDeadline"), K2::PC_Float);
    Member(Blueprint, TEXT("ShieldDuration"), K2::PC_Float);
    Member(Blueprint, TEXT("SearchIndex"), K2::PC_Int);
    Compile(Blueprint);
    MakeItemLookup(Blueprint);
    MakeDurationLookup(Blueprint);
    MakeOwnedActorLookup(Blueprint, TEXT("FindOwnedShield"), Stock.Bubble);
    MakeOwnedActorLookup(Blueprint, TEXT("FindReturningShield"), Stock.Mover);
    MakePanelLookup(Blueprint, Stock);
    MakePlacementRequest(Blueprint);
    MakeHide(Blueprint);
    Compile(Blueprint);
    MakeShow(Blueprint, WidgetClass, Stock.Cooldown, Glyph);
    Compile(Blueprint);
    MakeSample(Blueprint, Stock);
    MakeLifecycle(Blueprint);
    Compile(Blueprint, true);
}

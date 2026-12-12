// Author and cook a local HUD actor and its shield progress widget.
#include "ShieldAuthor.h"

#include "Animation/WidgetAnimation.h"
#include "Channels/MovieSceneChannelProxy.h"
#include "Channels/MovieSceneFloatChannel.h"
#include "MovieScene.h"
#include "Tracks/MovieSceneColorTrack.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/AssetRegistryState.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SaveGame.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CallArrayFunction.h"
#include "K2Node_ClassDynamicCast.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_Event.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_GetArrayItem.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_Self.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetArrayLibrary.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "WidgetBlueprint.h"

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, FSD, "FSD");

namespace
{
using K2 = UEdGraphSchema_K2;
using Gameplay = UGameplayStatics;
using System = UKismetSystemLibrary;

// These are the only packages released in the mod.
constexpr TCHAR CavePath[] = TEXT("/Game/ShieldLifecycleHUD/InitCave");
constexpr TCHAR WidgetPath[] = TEXT("/Game/ShieldLifecycleHUD/WBP_ShieldLifecycle");
// The optional placement bridge is loaded only when the other mod is active.
constexpr TCHAR PlacementPath[] = TEXT("/Game/ShieldLifecycleHUD/WBP_CenteredPlacement");
// Resolve the stock glyph and slot from the installed game when the Pak loads.
constexpr TCHAR IconPath[] = TEXT("/Game/UI/MainOnscreenHUD/CooldownDisplay/Icon_CD_ShieldGen");
constexpr TCHAR CooldownPath[] = TEXT("/Game/UI/MainOnscreenHUD/CooldownDisplay/HUD_CooldownWidget");
constexpr TCHAR ManagerPath[] = TEXT("/Game/UI/MainOnscreenHUD/CooldownDisplay/HUD_CoolDownManager");
constexpr TCHAR HudPath[] = TEXT("/Game/UI/MainOnscreenHUD/HUD_Main");
constexpr TCHAR BubblePath[] = TEXT("/Game/WeaponsNTools/ShieldGenerator/BP_ShieldRegenerator");
constexpr TCHAR MoverPath[] = TEXT("/Game/WeaponsNTools/ShieldGenerator/BP_ShieldRegenerator_Mover");
// The stock equipment query keys both duration upgrades by the live item class.
constexpr TCHAR ItemPath[] = TEXT("/Game/WeaponsNTools/ShieldGenerator/WPN_ShieldRegeneratorItem");
constexpr const TCHAR* DurationUpgradePaths[] = {
    TEXT("/Game/WeaponsNTools/ShieldGenerator/UPG_ShieldGenerator_B_Duration"),
    TEXT("/Game/WeaponsNTools/ShieldGenerator/UPG_ShieldGenerator_C_Duration_2"),
};
// Stock duration and the increase from each of the two equipable duration upgrades.
constexpr TCHAR BaseDuration[] = TEXT("6.0");
constexpr TCHAR DurationPerUpgrade[] = TEXT("3.0");
// The original dynamic cooldown entry has a 75-unit square layout.
constexpr float IconSize = 75.0f;
// The shield state and visible fill update in game time.
constexpr TCHAR SampleInterval[] = TEXT("0.05");
// Keep the ready sine cycle at 2.8 seconds.
constexpr TCHAR ReadyRadiansPerSecond[] = TEXT("2.24399475");
// Raise the original ready opacity from 0.75 to 1.0 at the peak.
constexpr TCHAR ReadyGainHalfRange[] = TEXT("0.16666666");
// Keep the depleted warning a muted brick red.
constexpr TCHAR DepletedTint[] = TEXT("(R=0.29,G=0.046,B=0.037,A=0.96)");
// Name of the looping warning on the local widget.
constexpr TCHAR WarningName[] = TEXT("DepletedPulse");
// Keep the deployed fill green with the native fill opacity.
constexpr TCHAR ActiveTint[] = TEXT("(R=0.31,G=1.0,B=0.14,A=0.75)");

// Blueprint fixtures preserve only the class and member names used at runtime.
struct StockClasses
{
    UClass* MainHud;
    UClass* Manager;
    UClass* Bubble;
    UClass* Mover;
    UClass* Cooldown;
};

#include "ShieldGraph.inl"

// Save an editor asset under the package name referenced by the runtime graph.
void Save(UObject* Asset)
{
    auto* Package = Asset->GetOutermost();
    FAssetRegistryModule::AssetCreated(Asset);
    Package->MarkPackageDirty();
    check(UPackage::SavePackage(Package, Asset, RF_Public | RF_Standalone,
        *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension())));
}

// Compile the graph before a subsequent Blueprint imports it.
void Compile(UBlueprint* Blueprint, bool bSave = false)
{
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Log;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::None, &Log);
    checkf(!Log.NumErrors && Blueprint->Status != BS_Error, TEXT("Could not compile %s"), *Blueprint->GetPathName());
    if (bSave) Save(Blueprint);
}

// Create either an actor Blueprint or a UMG Widget Blueprint.
UBlueprint* Make(const TCHAR* Path, UClass* Parent)
{
    const bool bWidget = Parent->IsChildOf(UUserWidget::StaticClass());
    return FKismetEditorUtilities::CreateBlueprint(Parent, CreatePackage(Path),
        FName(*FPackageName::GetLongPackageAssetName(Path)), BPTYPE_Normal,
        bWidget ? UWidgetBlueprint::StaticClass() : UBlueprint::StaticClass(),
        bWidget ? UWidgetBlueprintGeneratedClass::StaticClass() : UBlueprintGeneratedClass::StaticClass(), TEXT("ShieldLifecycle"));
}

// Declare a Blueprint-visible stock member or local state variable.
void Member(UBlueprint* Blueprint, const TCHAR* Name, FName Category, UClass* Class = nullptr)
{
    check(FBlueprintEditorUtils::AddMemberVariable(Blueprint, Name, Type(Category, Class)));
}

// Compile references to the original cooldown column and deployable shield class.
StockClasses MakeStockClasses()
{
    auto* Manager = Make(ManagerPath, UUserWidget::StaticClass());
    Member(Manager, TEXT("IconBox"), K2::PC_Object, UVerticalBox::StaticClass());
    Compile(Manager, true);
    auto* Hud = Make(HudPath, UFSDMainHUDWidget::StaticClass());
    Member(Hud, TEXT("CoolDownManager"), K2::PC_Object, Manager->GeneratedClass);
    Compile(Hud, true);
    auto* Bubble = Make(BubblePath, AShieldGeneratorActor::StaticClass());
    Member(Bubble, TEXT("ShieldActive"), K2::PC_Boolean);
    Compile(Bubble, true);
    auto* Mover = Make(MoverPath, AActor::StaticClass());
    Compile(Mover, true);
    auto* Cooldown = Make(CooldownPath, UUserWidget::StaticClass());
    Member(Cooldown, TEXT("ProgressMaterial"), K2::PC_Object, UMaterialInstanceDynamic::StaticClass());
    FEdGraphPinType ColorType;
    ColorType.PinCategory = K2::PC_Struct;
    ColorType.PinSubCategoryObject = TBaseStructure<FLinearColor>::Get();
    check(FBlueprintEditorUtils::AddMemberVariable(Cooldown, TEXT("FillTint"), ColorType));
    Compile(Cooldown, true);
    return {Hud->GeneratedClass, Manager->GeneratedClass, Bubble->GeneratedClass, Mover->GeneratedClass, Cooldown->GeneratedClass};
}

// Keep the original glyph supplied by the game at runtime.
UTexture2D* MakeGlyphReference()
{
    auto* Glyph = NewObject<UTexture2D>(CreatePackage(IconPath),
        FName(*FPackageName::GetLongPackageAssetName(IconPath)), RF_Public | RF_Standalone);
    const uint8 Pixel[] = {255, 255, 255, 255};
    Glyph->Source.Init(1, 1, 1, 1, TSF_BGRA8, Pixel);
    Save(Glyph);
    return Glyph;
}

// Modulate the wrapper's RGB at display rate without touching the stock layout or opacity.
void MakeWarningAnimation(UWidgetBlueprint* Blueprint)
{
    auto* Animation = NewObject<UWidgetAnimation>(Blueprint, WarningName);
    Blueprint->Animations.Add(Animation);
    auto* Scene = NewObject<UMovieScene>(Animation, WarningName);
    Animation->MovieScene = Scene;
    // Mission map BlinkWarning uses 60,000 ticks per second.
    Scene->SetTickResolutionDirectly(FFrameRate(60000, 1));
    constexpr int32 End = 72000;     // One full pulse lasts 1.2 seconds.
    Scene->SetPlaybackRange(0, End + 1);
    auto& Binding = Animation->AnimationBindings.AddDefaulted_GetRef();
    Binding.bIsRootWidget = true;
    Binding.WidgetName = Blueprint->GetFName();
    Binding.AnimationGuid = Scene->AddPossessable(Blueprint->GetName(), UUserWidget::StaticClass());
    auto* Track = Scene->AddTrack<UMovieSceneColorTrack>(Binding.AnimationGuid);
    Track->SetPropertyNameAndPath(TEXT("ColorAndOpacity"), TEXT("ColorAndOpacity"));
    auto* Section = Track->CreateNewSection();
    Section->SetRange(TRange<FFrameNumber>::All());
    Section->EvalOptions.EnableAndSetCompletionMode(EMovieSceneCompletionMode::RestoreState);
    Track->AddSection(*Section);
    auto Channels = Section->GetChannelProxy().GetChannels<FMovieSceneFloatChannel>();
    // Reduce linear brightness equally on R, G and B to preserve hue. Leave alpha unkeyed.
    constexpr float LowGain = 0.60f;
    for (int32 Component : {0, 1, 2})
    {
        Channels[Component]->AddCubicKey(0, 1.0f, RCTM_User);
        // Match the endpoints to avoid a flash at the loop boundary.
        Channels[Component]->AddCubicKey(End / 2, LowGain, RCTM_User);
        Channels[Component]->AddCubicKey(End, 1.0f, RCTM_User);
    }
}

// Wrap the stock widget so the cooldown manager keeps its own recharge entries separate.
UClass* MakeWidget()
{
    auto* Blueprint = CastChecked<UWidgetBlueprint>(Make(WidgetPath, UUserWidget::StaticClass()));
    auto* Slot = Blueprint->WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ShieldSlot"));
    Slot->bIsVariable = true;
    Slot->SetWidthOverride(IconSize);
    Slot->SetHeightOverride(IconSize);
    Slot->SetVisibility(ESlateVisibility::HitTestInvisible);
    Blueprint->WidgetTree->RootWidget = Slot;
    MakeWarningAnimation(Blueprint);
    Compile(Blueprint, true);
    return Blueprint->GeneratedClass;
}

#include "ShieldRuntime.inl"

// Exclude all stock-name fixtures from the player archive and asset registry.
bool WriteRegistry(const FString& InputPath, const FString& OutputPath)
{
    TUniquePtr<FArchive> Input(IFileManager::Get().CreateFileReader(*InputPath));
    FAssetRegistryState State;
    if (!Input || !State.Load(*Input)) return false;
    const TSet<FName> Packages{FName(CavePath), FName(WidgetPath), FName(PlacementPath)};
    FAssetRegistrySerializationOptions Options;
    Options.bSerializeAssetRegistry = true;
    Options.bSerializePackageData = true;
    State.PruneAssetData(Packages, {}, Options);
    for (const auto Package : Packages)
        if (!State.GetAssetsByPackageName(Package).Num()) return false;
    TUniquePtr<FArchive> Output(IFileManager::Get().CreateFileWriter(*OutputPath));
    return Output && State.Save(*Output, Options);
}
}

// Run the editor-only authoring or registry pass.
int32 UShieldAuthorCommandlet::Main(const FString& Params)
{
    FString In, Out;
    if (FParse::Value(*Params, TEXT("RegistryInput="), In) && FParse::Value(*Params, TEXT("RegistryOutput="), Out))
        return WriteRegistry(In, Out) ? 0 : 1;
    const auto Stock = MakeStockClasses();
    MakePlacementBridge(Stock);
    MakeController(Stock, MakeWidget(), MakeGlyphReference());
    UE_LOG(LogTemp, Display, TEXT("SHIELD_LIFECYCLE_GENERATED"));
    return 0;
}

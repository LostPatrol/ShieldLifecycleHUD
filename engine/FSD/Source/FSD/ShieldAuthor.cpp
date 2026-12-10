// Author and cook a local HUD actor and its shield progress widget.
#include "ShieldAuthor.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/AssetRegistryState.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateNoResource.h"
#include "Components/ProgressBar.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CallArrayFunction.h"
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
// Resolve the stock glyph and slot from the installed game when the Pak loads.
constexpr TCHAR IconPath[] = TEXT("/Game/UI/MainOnscreenHUD/CooldownDisplay/Icon_CD_ShieldGen");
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
// Match the stock cooldown row's reference geometry and sampler responsiveness.
constexpr float IconSize = 95.0f;
constexpr TCHAR SampleInterval[] = TEXT("0.05");
// Full and dark portions stay legible over varied cave backgrounds.
constexpr TCHAR ReadyTint[] = TEXT("(R=0.58,G=0.78,B=1.0,A=1.0)");
constexpr TCHAR ActiveTint[] = TEXT("(R=0.31,G=1.0,B=0.14,A=1.0)");
const FLinearColor SpentTint(0.08f, 0.14f, 0.23f, 0.86f);

// Blueprint fixtures preserve only the class and member names used at runtime.
struct StockClasses
{
    UClass* MainHud;
    UClass* Manager;
    UClass* Bubble;
    UClass* Mover;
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
    return {Hud->GeneratedClass, Manager->GeneratedClass, Bubble->GeneratedClass, Mover->GeneratedClass};
}

// Fill the stock icon from the bottom, with a visible silhouette at zero percent.
UClass* MakeWidget()
{
    auto* Glyph = NewObject<UTexture2D>(CreatePackage(IconPath),
        FName(*FPackageName::GetLongPackageAssetName(IconPath)), RF_Public | RF_Standalone);
    const uint8 Pixel[] = {255, 255, 255, 255};
    Glyph->Source.Init(1, 1, 1, 1, TSF_BGRA8, Pixel);
    Save(Glyph);

    auto* Blueprint = CastChecked<UWidgetBlueprint>(Make(WidgetPath, UUserWidget::StaticClass()));
    auto* Fill = Blueprint->WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("ShieldFill"));
    Fill->bIsVariable = true;
    Fill->SetVisibility(ESlateVisibility::HitTestInvisible);
    Fill->BarFillType = EProgressBarFillType::BottomToTop;
    Fill->BorderPadding = FVector2D::ZeroVector;
    Fill->SetFillColorAndOpacity(FLinearColor::White);
    FSlateBrush Brush;
    Brush.SetResourceObject(Glyph);
    Brush.ImageSize = FVector2D(IconSize, IconSize);
    Brush.DrawAs = ESlateBrushDrawType::Image;
    Fill->WidgetStyle.SetFillImage(Brush);
    Fill->WidgetStyle.SetMarqueeImage(FSlateNoResource(Brush.ImageSize));
    Brush.TintColor = FSlateColor(SpentTint);
    Fill->WidgetStyle.SetBackgroundImage(Brush);
    Blueprint->WidgetTree->RootWidget = Fill;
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
    const TSet<FName> Packages{FName(CavePath), FName(WidgetPath)};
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
    MakeController(Stock, MakeWidget());
    UE_LOG(LogTemp, Display, TEXT("SHIELD_LIFECYCLE_GENERATED"));
    return 0;
}

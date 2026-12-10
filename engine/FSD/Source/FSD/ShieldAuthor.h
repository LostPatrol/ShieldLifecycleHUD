// Declare the authoring commandlet and its editor-only stock type fixtures.
#pragma once

#include "Blueprint/UserWidget.h"
#include "Commandlets/Commandlet.h"
#include "Components/ActorComponent.h"
#include "Engine/DataAsset.h"
#include "GameFramework/Character.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerState.h"
#include "ShieldAuthor.generated.h"

UCLASS()
class UShieldAuthorCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    // Generate the Blueprint assets or filter their cooked registry.
    virtual int32 Main(const FString& Params) override;
};

UCLASS(Abstract, Blueprintable)
class UFSDMainHUDWidget : public UUserWidget
{
    GENERATED_BODY()
};

UCLASS(Blueprintable)
class AFSDHUD : public AHUD
{
    GENERATED_BODY()
public:
    // Read the root widget of the original mission HUD.
    UFUNCTION(BlueprintCallable, BlueprintPure, BlueprintImplementableEvent)
    UFSDMainHUDWidget* GetHUDWidget() const;
};

UENUM(BlueprintType)
enum class EItemCategory : uint8
{
    PrimaryWeapon,
    SecondaryWeapon,
    TraversalTool,
    ClassTool,
    Grenade,
    Flare,
    MiningTool,
    Armor,
};

UCLASS(Abstract, Blueprintable)
class AItem : public AActor
{
    GENERATED_BODY()
};

UCLASS(BlueprintType)
class UInventoryComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    // Resolve an item in an inventory slot even when it is holstered.
    UFUNCTION(BlueprintPure)
    AItem* GetItem(EItemCategory Category) const { return nullptr; }
};

UCLASS(BlueprintType)
class UCapacityBasedItemAggregator : public UActorComponent
{
    GENERATED_BODY()
public:
    // Read the number of available throws or ready shields.
    UFUNCTION(BlueprintPure)
    int32 GetCurrentAmount() const { return 0; }
};

UCLASS(BlueprintType)
class UCapacityHoldingItemAggregator : public UCapacityBasedItemAggregator
{
    GENERATED_BODY()
};

UCLASS(Blueprintable)
class AShieldGeneratorItem : public AItem
{
    GENERATED_BODY()
public:
    UPROPERTY(BlueprintReadOnly)
    UCapacityHoldingItemAggregator* ChargeCapacity = nullptr;

    UPROPERTY(BlueprintReadOnly)
    UCapacityHoldingItemAggregator* CarryCapacity = nullptr;

    // Use the native charging flag to defer display to the original HUD.
    UFUNCTION(BlueprintPure)
    bool GetIsRecharging() const { return false; }
};

UCLASS(Blueprintable)
class AShieldGeneratorActor : public AActor
{
    GENERATED_BODY()
public:
    UPROPERTY(BlueprintReadOnly)
    float GeneratorLifetime = 0;
};

UCLASS(BlueprintType)
class AFSDPlayerState : public APlayerState
{
    GENERATED_BODY()
};

UCLASS(BlueprintType)
class UPlayerCharacterID : public UDataAsset
{
    GENERATED_BODY()
};

UCLASS(BlueprintType)
class UItemUpgrade : public UDataAsset
{
    GENERATED_BODY()
};

UCLASS(BlueprintType)
class UUpgradableGearComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    // Read the owning player's equipped loadout through the standard gear API.
    UFUNCTION(BlueprintPure)
    static bool GetIsItemUpgradeEquipped(AFSDPlayerState* Player, TSubclassOf<AActor> itemClass,
        UItemUpgrade* ItemUpgrade, UPlayerCharacterID* characterID) { return false; }
};

UCLASS(BlueprintType)
class APlayerCharacter : public ACharacter
{
    GENERATED_BODY()
public:
    UPROPERTY(BlueprintReadOnly)
    UInventoryComponent* InventoryComponent = nullptr;

    UPROPERTY(BlueprintReadOnly)
    UPlayerCharacterID* characterID = nullptr;

    // Resolve the selected character's loadout state on the local peer.
    UFUNCTION(BlueprintPure)
    AFSDPlayerState* GetPlayerState() const { return nullptr; }
};

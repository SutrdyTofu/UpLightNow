// EndingComponent.cpp

#include "EndingComponent.h"

#include "InteractNoteComponent.h"
#include "RunEndingSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

UEndingComponent::UEndingComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	NameQuestion = FText::FromString(TEXT("\uC218\uD589\uC790\uC758 \uC774\uB984\uC740 \uBB34\uC5C7\uC778\uAC00?"));
	DefaultName = TEXT("\uC774\uB984 \uC5C6\uB294 \uC218\uD589\uC790");
	RecordTitle = FText::FromString(TEXT("\uC218\uD589\uC758 \uAE30\uB85D"));
	FarewellText = FText::FromString(TEXT("\uB0B4 \uB108\uB97C \uAE30\uC5B5\uD558\uACA0\uB2E4 \uC218\uD589\uC790\uC5EC..."));

	// ---------- 엔딩 크레딧 기본 내용 ----------
	GameTitle = FText::FromString(TEXT("Let there be light"));
	{
		FCreditSection Team;
		Team.Heading = FText::FromString(TEXT("\uB9CC\uB4E0 \uC0AC\uB78C\uB4E4"));
		Team.bMajorHeading = true;
		Team.Lines.Add(TEXT("202311104  \uC784\uC8FC\uC131"));
		Team.Lines.Add(TEXT("202311091  \uC2E0\uBBFC\uADDC"));
		Team.Lines.Add(TEXT("202311093  \uC720\uC120\uC6C5"));
		Team.Lines.Add(TEXT("202311097  \uC774\uC6A9\uC900"));
		CreditSections.Add(Team);
	}
	{
		FCreditSection Assets;
		Assets.Heading = FText::FromString(TEXT("\uC0AC\uC6A9\uD55C \uC5D0\uC14B"));
		Assets.bMajorHeading = true;
		CreditSections.Add(Assets);
	}
	{
		// Content/asset/AI_Character, AI_Object 폴더의 에셋
		FCreditSection AI;
		AI.Heading = FText::FromString(TEXT("AI \uC0DD\uC131 \uC5D0\uC14B"));
		AI.bMajorHeading = false;
		AI.Columns = 3;
		AI.Lines.Add(TEXT("Monk"));
		AI.Lines.Add(TEXT("Arcane Leather Tome"));
		AI.Lines.Add(TEXT("Arcane Star Pad"));
		AI.Lines.Add(TEXT("Asphalt Edge Slab"));
		AI.Lines.Add(TEXT("Asphalt Manhole Road"));
		AI.Lines.Add(TEXT("Asphalt Road Ramp"));
		AI.Lines.Add(TEXT("Astrolabe Brass Disc"));
		AI.Lines.Add(TEXT("Black Stepped Pyramid"));
		AI.Lines.Add(TEXT("Box"));
		AI.Lines.Add(TEXT("Brass Diving Helmet"));
		AI.Lines.Add(TEXT("Brass Dome Post"));
		AI.Lines.Add(TEXT("Brass Telescope Stand"));
		AI.Lines.Add(TEXT("Brick Arch Block"));
		AI.Lines.Add(TEXT("Broken Fluted Pillar"));
		AI.Lines.Add(TEXT("Carved Stone Plinth"));
		AI.Lines.Add(TEXT("Cassette Tape"));
		AI.Lines.Add(TEXT("Celestial Globe Pedestal"));
		AI.Lines.Add(TEXT("Celestial Map Altar"));
		AI.Lines.Add(TEXT("Charcoal Velvet Block"));
		AI.Lines.Add(TEXT("Concrete Barrier"));
		AI.Lines.Add(TEXT("Concrete Utility Box"));
		AI.Lines.Add(TEXT("Corrugated Metal Frame"));
		AI.Lines.Add(TEXT("Corrugated Steel Crate"));
		AI.Lines.Add(TEXT("Dark Framed Crate"));
		AI.Lines.Add(TEXT("Dark Iron Briefcase"));
		AI.Lines.Add(TEXT("Dark Stone Block"));
		AI.Lines.Add(TEXT("Dark Stone Slab"));
		AI.Lines.Add(TEXT("Emerald Marble Step"));
		AI.Lines.Add(TEXT("Granite Stone Block"));
		AI.Lines.Add(TEXT("Hazard Concrete Block"));
		AI.Lines.Add(TEXT("Hexagonal Stone Pillar"));
		AI.Lines.Add(TEXT("Iron Coal Hopper"));
		AI.Lines.Add(TEXT("Iron Cog Gear"));
		AI.Lines.Add(TEXT("Iron Gear Bollard"));
		AI.Lines.Add(TEXT("Iron Mine Cart"));
		AI.Lines.Add(TEXT("Iron Octagon Column"));
		AI.Lines.Add(TEXT("Iron Sphere Pedestal"));
		AI.Lines.Add(TEXT("Leather Suitcase"));
		AI.Lines.Add(TEXT("Lectern Tome Stand"));
		AI.Lines.Add(TEXT("Limestone Carved Slab"));
		AI.Lines.Add(TEXT("Marble Brass Chest"));
		AI.Lines.Add(TEXT("Marble Brass Obelisk"));
		AI.Lines.Add(TEXT("Metal Dial Safe"));
		AI.Lines.Add(TEXT("Military Aerial Bomb"));
		AI.Lines.Add(TEXT("Mossy Octagon Urn"));
		AI.Lines.Add(TEXT("Naval Cannon"));
		AI.Lines.Add(TEXT("Obsidian Gold Armchair"));
		AI.Lines.Add(TEXT("Red Cargo Container"));
		AI.Lines.Add(TEXT("Red Steel Crate"));
		AI.Lines.Add(TEXT("Relic Disc"));
		AI.Lines.Add(TEXT("Riveted Iron Drum"));
		AI.Lines.Add(TEXT("Riveted Steel Wedge"));
		AI.Lines.Add(TEXT("Rough Asphalt Slab"));
		AI.Lines.Add(TEXT("Rough Rock Slab"));
		AI.Lines.Add(TEXT("Ruined Stone Crate"));
		AI.Lines.Add(TEXT("Rune Stone Pedestal"));
		AI.Lines.Add(TEXT("Rusted Iron Anchor"));
		AI.Lines.Add(TEXT("Rusted Iron Auger"));
		AI.Lines.Add(TEXT("Rusted Iron Cube"));
		AI.Lines.Add(TEXT("Rusted Red Drum"));
		AI.Lines.Add(TEXT("Rusted Spiral Drum"));
		AI.Lines.Add(TEXT("Rusted Steel Chest"));
		AI.Lines.Add(TEXT("Sandstone Block"));
		AI.Lines.Add(TEXT("SciFi Octagon Container"));
		AI.Lines.Add(TEXT("SciFi Octagon Hatch"));
		AI.Lines.Add(TEXT("SciFi Octagon Pad"));
		AI.Lines.Add(TEXT("Ship Propeller"));
		AI.Lines.Add(TEXT("Ship Steering Wheel"));
		AI.Lines.Add(TEXT("Snowy Barrel Platform"));
		AI.Lines.Add(TEXT("Snowy Geodesic Dome"));
		AI.Lines.Add(TEXT("Snowy Hexagon Deck"));
		AI.Lines.Add(TEXT("Snowy Red Booth"));
		AI.Lines.Add(TEXT("Snowy Steel Stairs"));
		AI.Lines.Add(TEXT("Snowy Stepped Rock"));
		AI.Lines.Add(TEXT("Snowy Striped Bollard"));
		AI.Lines.Add(TEXT("Snowy Tarp Pallet"));
		AI.Lines.Add(TEXT("Snowy Wooden Barrel"));
		AI.Lines.Add(TEXT("Stacked Mahogany Boxes"));
		AI.Lines.Add(TEXT("Stacked Stone Pillar"));
		AI.Lines.Add(TEXT("Steel Anvil"));
		AI.Lines.Add(TEXT("Steel Cabinet"));
		AI.Lines.Add(TEXT("Steel Hatch Door"));
		AI.Lines.Add(TEXT("Steel RedBand Barrel"));
		AI.Lines.Add(TEXT("Steel Storage Box"));
		AI.Lines.Add(TEXT("Stone Ammonite Disc"));
		AI.Lines.Add(TEXT("Stone Base Bollard"));
		AI.Lines.Add(TEXT("Stone Block"));
		AI.Lines.Add(TEXT("Stone Corner Stairs"));
		AI.Lines.Add(TEXT("Stone Dice"));
		AI.Lines.Add(TEXT("Stone Gear Chest"));
		AI.Lines.Add(TEXT("Stone Grate Vent"));
		AI.Lines.Add(TEXT("Stone Rook Tower"));
		AI.Lines.Add(TEXT("Stone Stair"));
		AI.Lines.Add(TEXT("Stone Watchtower"));
		AI.Lines.Add(TEXT("Strapped Metal Ingots"));
		AI.Lines.Add(TEXT("Strapped Wood Box"));
		AI.Lines.Add(TEXT("Tapered Stone Crate"));
		AI.Lines.Add(TEXT("Terracotta Stone Jar"));
		AI.Lines.Add(TEXT("Terracotta Tile Block"));
		AI.Lines.Add(TEXT("Tile Block"));
		AI.Lines.Add(TEXT("Tree Stump"));
		AI.Lines.Add(TEXT("Vinyl Turntable"));
		AI.Lines.Add(TEXT("Weathered Timber Beam"));
		AI.Lines.Add(TEXT("Weathered Wood Deck"));
		AI.Lines.Add(TEXT("Wood Concrete Platform"));
		AI.Lines.Add(TEXT("Wood Metal Cabinet"));
		AI.Lines.Add(TEXT("Wooden Cable Spool"));
		AI.Lines.Add(TEXT("Wooden Chest"));
		AI.Lines.Add(TEXT("Wooden Deck Panel"));
		AI.Lines.Add(TEXT("Wooden Hatch Door"));
		AI.Lines.Add(TEXT("Wooden Pulley Block"));
		AI.Lines.Add(TEXT("Wooden Trestle Bench"));
		AI.Lines.Add(TEXT("Wooden Wedge Block"));
		CreditSections.Add(AI);
	}
	{
		FCreditSection Fab;
		Fab.Heading = FText::FromString(TEXT("Fab \uC5D0\uC14B"));
		Fab.bMajorHeading = false;
		Fab.Lines.Add(TEXT("City Sample Buildings"));
		Fab.Lines.Add(TEXT("Stylized Bridge"));
		Fab.Lines.Add(TEXT("Overgrown Factory Environment"));
		Fab.Lines.Add(TEXT("Fanal Forest - Silver Laurel Tree"));
		Fab.Lines.Add(TEXT("Free Hill Rock Mountain Terrain"));
		Fab.Lines.Add(TEXT("Black Cherry Broken Trunks"));
		Fab.Lines.Add(TEXT("Simple Rocks"));
		Fab.Lines.Add(TEXT("Free Pack - Stick Man"));
		Fab.Lines.Add(TEXT("Free Animation Library"));
		Fab.Lines.Add(TEXT("Free Sample Animation Set"));
		Fab.Lines.Add(TEXT("Quixel Megascans"));
		CreditSections.Add(Fab);
	}
}

void UEndingComponent::BeginPlay()
{
	Super::BeginPlay();

	if (URunEndingSubsystem* Sub = GetWorld() ? GetWorld()->GetSubsystem<URunEndingSubsystem>() : nullptr)
	{
		// 엔딩이 있는 레벨에서만 시간을 잼
		Sub->ArmTimer();
	}

	if (AActor* Owner = GetOwner())
	{
		TArray<UInteractNoteComponent*> Notes;
		Owner->GetComponents<UInteractNoteComponent>(Notes);
		for (UInteractNoteComponent* Note : Notes)
		{
			Note->OnNoteOpened.AddUniqueDynamic(this, &UEndingComponent::HandleNoteOpened);
			Note->OnNoteClosed.AddUniqueDynamic(this, &UEndingComponent::HandleNoteClosed);
		}
	}
}

void UEndingComponent::HandleNoteOpened(UInteractNoteComponent* Note)
{
	if (URunEndingSubsystem* Sub = GetWorld() ? GetWorld()->GetSubsystem<URunEndingSubsystem>() : nullptr)
	{
		Sub->StopTimer();
	}
}

void UEndingComponent::HandleNoteClosed(UInteractNoteComponent* Note)
{
	if (URunEndingSubsystem* Sub = GetWorld() ? GetWorld()->GetSubsystem<URunEndingSubsystem>() : nullptr)
	{
		Sub->BeginEnding(this);
	}
}

// Ashmarket prototype: the Gut.

#include "GutTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "GutGameInstance.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

/**
 *  Ashmarket.Gut.SavedWhole    a game is written beside the one on disk and moved over it, and the last good one is kept;
 *                              a game that will not load is not replaced by a new one: the last good one is taken up, and
 *                              the broken file is put aside (the audit of 30 November, B). Under a name of its own, so
 *                              that nobody's games are touched.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGutSavedWholeTest, "Ashmarket.Gut.SavedWhole", GutTests::Flags)

bool FGutSavedWholeTest::RunTest(const FString& Parameters)
{
	using namespace GutTests;
	using FStep = FScriptCommand::FStep;

	if (!OpenCage(this, true))
	{
		return false;
	}

	TArray<FStep> Steps;

	Steps.Add({ 0.3f, [this](const FFight& Fight)
	{
		UGutGameInstance* Run = Fight.GameMode->GetGameInstance<UGutGameInstance>();

		const FString Slot = TEXT("GutSavedWholeTrial");
		const FString Path = FPaths::ProjectSavedDir() / TEXT("SaveGames") / (Slot + TEXT(".sav"));
		const FString Last = Path + TEXT(".bak");
		const FString Broken = Path + TEXT(".broken");

		IFileManager& Files = IFileManager::Get();

		for (const FString& Old : { Path, Last, Broken, Path + TEXT(".new") })
		{
			Files.Delete(*Old, false, true, true);
		}

		// this test's own slot, with saving on for as long as it takes
		const bool bWasEnabled = Run->bSaveEnabled;
		const FString WasSlot = Run->SaveSlotName;
		const FString WasStem = Run->GameSlotStem;
		const bool bWasGood = Run->bDiskGameGood;
		const FTownStoryState WasStory = Run->Story;

		Run->bSaveEnabled = true;
		Run->SaveSlotName = Slot;
		Run->GameSlotStem = Slot;
		Run->bDiskGameGood = false;

		Run->Story.Marks.Add(FName("savedwhole"), 1);

		TestTrue(TEXT("A game is written"), Run->SaveRun());
		TestTrue(TEXT("It is on disk"), Files.FileExists(*Path) && Files.FileSize(*Path) > 0);
		TestFalse(TEXT("Nothing is left beside it"), Files.FileExists(*(Path + TEXT(".new"))));
		TestFalse(TEXT("There was no earlier one to keep"), Files.FileExists(*Last));

		Run->Story.Marks.Add(FName("savedwhole"), 2);

		TestTrue(TEXT("It is written again"), Run->SaveRun());
		TestTrue(TEXT("And the one before it is kept as the last good one"), Files.FileExists(*Last) && Files.FileSize(*Last) > 0);

		// the game on disk is cut short, as a crash in the middle of a write in place would leave it
		TArray<uint8> Stump;
		FFileHelper::LoadFileToArray(Stump, *Path);
		Stump.SetNum(Stump.Num() / 2);

		const int32 Cut = Stump.Num();

		FFileHelper::SaveArrayToFile(Stump, *Path);

		Run->Story.Marks.Remove(FName("savedwhole"));
		Run->bDiskGameGood = false;

		AddExpectedError(TEXT("would not load"), EAutomationExpectedErrorFlags::Contains, 0);

		TestTrue(TEXT("A game that will not load is not the end of it"), Run->LoadRun());
		TestEqual(TEXT("The last good one is taken up: the game as it stood one save before"), Run->Story.Marks.FindRef(FName("savedwhole")), 1);
		TestTrue(TEXT("The broken file is put aside, not written over"), Files.FileExists(*Broken) && Files.FileSize(*Broken) == Cut);

		TestTrue(TEXT("And the game on disk is one that loads again"), UGameplayStatics::LoadGameFromSlot(Slot, 0) != nullptr);

		// and a file of something else altogether, which the engine itself must never be handed: it stops the program
		TArray<uint8> Rubbish;
		Rubbish.Init(7, 64);

		FFileHelper::SaveArrayToFile(Rubbish, *Path);

		Run->Story.Marks.Remove(FName("savedwhole"));
		Run->bDiskGameGood = false;

		TestTrue(TEXT("Rubbish in the slot is not the end of it either"), Run->LoadRun());
		TestEqual(TEXT("The last good one is taken up again"), Run->Story.Marks.FindRef(FName("savedwhole")), 1);

		// a broken game on disk is not kept as the last good one when the next is written
		FFileHelper::SaveArrayToFile(Stump, *Path);

		Run->bDiskGameGood = false;
		Run->Story.Marks.Add(FName("savedwhole"), 3);

		TestTrue(TEXT("Written over a broken file"), Run->SaveRun());

		TArray<uint8> Kept;
		FFileHelper::LoadFileToArray(Kept, *Last);

		TestTrue(TEXT("The last good one is still the good one"), Kept.Num() > Cut);

		// as it was
		for (const FString& Old : { Path, Last, Broken, Path + TEXT(".new") })
		{
			Files.Delete(*Old, false, true, true);
		}

		Run->Story = WasStory;
		Run->SaveSlotName = WasSlot;
		Run->GameSlotStem = WasStem;
		Run->bSaveEnabled = bWasEnabled;
		Run->bDiskGameGood = bWasGood;
	} });

	ADD_LATENT_AUTOMATION_COMMAND(FScriptCommand(this, MoveTemp(Steps)));

	return true;
}

/**
 *  Ashmarket.Gut.SavedBuild    a game says which build wrote it down; one written by a later build than this is played and
 *                              never written over (the audit of 30 November, C). Under a name of its own.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGutSavedBuildTest, "Ashmarket.Gut.SavedBuild", GutTests::Flags)

bool FGutSavedBuildTest::RunTest(const FString& Parameters)
{
	using namespace GutTests;
	using FStep = FScriptCommand::FStep;

	if (!OpenCage(this, true))
	{
		return false;
	}

	TArray<FStep> Steps;

	Steps.Add({ 0.3f, [this](const FFight& Fight)
	{
		UGutGameInstance* Run = Fight.GameMode->GetGameInstance<UGutGameInstance>();

		const FString Slot = TEXT("GutSavedBuildTrial");
		const FString Path = FPaths::ProjectSavedDir() / TEXT("SaveGames") / (Slot + TEXT(".sav"));

		IFileManager& Files = IFileManager::Get();

		for (const FString& Old : { Path, Path + TEXT(".bak"), Path + TEXT(".broken"), Path + TEXT(".new") })
		{
			Files.Delete(*Old, false, true, true);
		}

		const bool bWasEnabled = Run->bSaveEnabled;
		const FString WasSlot = Run->SaveSlotName;
		const FString WasStem = Run->GameSlotStem;
		const bool bWasGood = Run->bDiskGameGood;
		const FTownStoryState WasStory = Run->Story;
		const int32 WasBuild = Run->GameBuild;
		const bool bWasNewer = Run->bGameIsNewer;

		Run->bSaveEnabled = true;
		Run->SaveSlotName = Slot;
		Run->GameSlotStem = Slot;
		Run->bDiskGameGood = false;
		Run->bGameIsNewer = false;

		Run->Story.Marks.Add(FName("savedbuild"), 1);

		TestTrue(TEXT("A game is written"), Run->SaveRun());

		const UGutSaveGame* Written = Cast<UGutSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0));

		TestTrue(TEXT("It says which build wrote it"), Written && Written->Build == UGutGameInstance::SaveBuild);

		// the same game, as a later build would have written it down
		UGutSaveGame* Later = Cast<UGutSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0));

		if (Later)
		{
			Later->Build = UGutGameInstance::SaveBuild + 1;
			Later->Story.Marks.Add(FName("savedbuild"), 7);

			UGameplayStatics::SaveGameToSlot(Later, Slot, 0);
		}

		const int64 Size = Files.FileSize(*Path);
		const FDateTime Stamp = Files.GetTimeStamp(*Path);

		AddExpectedError(TEXT("was written down by build"), EAutomationExpectedErrorFlags::Contains, 1);

		Run->Story.Marks.Remove(FName("savedbuild"));

		TestTrue(TEXT("A later build's game is taken up"), Run->LoadRun());
		TestEqual(TEXT("As that build left it"), Run->Story.Marks.FindRef(FName("savedbuild")), 7);
		TestTrue(TEXT("And is known to be a later build's"), Run->bGameIsNewer && Run->GameBuild == UGutGameInstance::SaveBuild + 1);

		Run->Story.Marks.Add(FName("savedbuild"), 8);

		TestFalse(TEXT("It is not written over"), Run->SaveRun());
		TestTrue(TEXT("The file is as it was"), Files.FileSize(*Path) == Size && Files.GetTimeStamp(*Path) == Stamp);
		TestTrue(TEXT("The list of games says so"), Run->DescribeGame(Run->Game).Contains(TEXT("will not save")));

		// a game of this build, or an older one, is written as ever
		Run->ClearRun();

		TestFalse(TEXT("A game begun afresh is nobody's but this build's"), Run->bGameIsNewer);

		// and no test reads or writes under the player's own names, whatever its command line says (asked, not tried on them)
		TestTrue(TEXT("Under a name of its own a test may write"), Run->MayWrite());

		Run->GameSlotStem = TEXT("GutRun");

		TestFalse(TEXT("Under the player's own names it may not"), Run->MayWrite());

		Run->GameSlotStem = Slot;

		// as it was
		for (const FString& Old : { Path, Path + TEXT(".bak"), Path + TEXT(".broken"), Path + TEXT(".new") })
		{
			Files.Delete(*Old, false, true, true);
		}

		Run->Story = WasStory;
		Run->SaveSlotName = WasSlot;
		Run->GameSlotStem = WasStem;
		Run->bSaveEnabled = bWasEnabled;
		Run->bDiskGameGood = bWasGood;
		Run->GameBuild = WasBuild;
		Run->bGameIsNewer = bWasNewer;
	} });

	ADD_LATENT_AUTOMATION_COMMAND(FScriptCommand(this, MoveTemp(Steps)));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

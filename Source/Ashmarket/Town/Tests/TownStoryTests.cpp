// Ashmarket: the town outside the cage.

#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "GutCrowd.h"
#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "Kismet/GameplayStatics.h"
#include "Tests/TownTestHelpers.h"

/**
 *  The town's story: its marks, what is asked of them and what changes them, and the work that is made of them.
 *
 *  Ashmarket.Town.Marks      what is asked of the marks and what is done to them, with no place needed but one to stand in
 *  Ashmarket.Town.TheCut     the Wardens' second piece of work: taken from Rook, twelve litres from each of two bars
 *                            on Rotgut Row, Tarp Nine found robbed, who robbed it learned from Mash and got back from
 *                            him at the gate, and Rook told; then the other ways it can be counted to him
 *  Ashmarket.Town.Rope       the Wardens' third piece of work: taken from Captain Voss in the Velvet Tin's court, the
 *                            Guildmaster paid to say where Ilya Brandt is, Brandt walked to the gate and handed to Rook,
 *                            and who stands under the gantry afterwards; then the other ways it can end, and the way in
 *                            among the sleepers
 *  Ashmarket.Town.GateDutyEnds   the other ways the shift can come out: she is held by the book, she is waved through
 *                            and the book finds it or does not, the tin is short, her water is taken and she is held anyway
 *  Ashmarket.Town.GateDuty   the Wardens' first piece of work, played through on the foot lane in the Gate Yard: taken
 *                            from Sergeant Rook, five read as they come up the tunnel, the one with the forged tag bought
 *                            a real one, the count taken back, and what the town remembers of it afterwards
 */
namespace StoryTests
{
	const TCHAR* MapPath = TEXT("/Game/Town/Lvl_MainStreet");

	/** A place on the map (x east, y north, in metres) as the level has it */
	FVector2D OnMap(float X, float Y)
	{
		return FVector2D((Y - 208.0f) * 100.0f, (X - 95.0f) * 100.0f);
	}

	/** Stands the player at a place in the level, on the ground the place has there, looking along a yaw */
	void StandOn(const FVector2D& Where, float Yaw)
	{
		const ATownGameMode* Town = TownTests::GetTown();
		AGutFighter* Walker = Town ? Town->GetWalker() : nullptr;

		if (!Walker || !Town->GetPlace())
		{
			return;
		}

		const float Z = Town->GetPlace()->GetGroundZ(Where.X) + Walker->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.0f;

		Walker->SetActorLocationAndRotation(FVector(Where.X, Where.Y, Z), FRotator(0.0f, Yaw, 0.0f), false, nullptr, ETeleportType::TeleportPhysics);

		if (AController* Eyes = Walker->GetController())
		{
			Eyes->SetControlRotation(FRotator(-6.0f, Yaw, 0.0f));
		}
	}

	/** One of the place's people by name, and by a word of when they are there, where several have one name */
	int32 Find(const TCHAR* Name, const TCHAR* When = TEXT(""))
	{
		return TownTests::GetTown()->GetPlace()->People.IndexOfByPredicate([Name, When](const FTownPerson& Person) { return Person.Name == Name && Person.When.Contains(When); });
	}

	bool IsStanding(int32 Person)
	{
		const ATownGameMode* Town = TownTests::GetTown();

		return Town && Town->GetPeople().IsValidIndex(Person) && Town->GetPeople()[Person] && Town->GetLedCount() >= 0 && !Town->IsPersonLed(Person);
	}

	/** Says the answer that has these words in it. False if it is not there to be said. */
	bool Say(const TCHAR* Words)
	{
		ATownGameMode* Town = TownTests::GetTown();
		const TArray<FString> Answers = Town->GetAnswers();
		const int32 Which = Answers.IndexOfByPredicate([Words](const FString& Answer) { return Answer.Contains(Words); });

		if (Which == INDEX_NONE)
		{
			return false;
		}

		while (Town->GetTalkChoice() != Which)
		{
			Town->HandleMenuInput(EGutMenuInput::Down);
		}

		Town->HandleMenuInput(EGutMenuInput::Confirm);

		return true;
	}

	/** The run as it was found, to be put back */
	struct FKept
	{
		bool bLadder = false;
		FGutLadderState Ladder;
		FGutLadderState RungStart;
		FTownStoryState Story;
		TArray<FGutBagItem> Bag;
	};
}

/**
 *  Ashmarket.Town.TinVisit   the Velvet Tin as a house: in from the court by the front door, six on the floor and the
 *                            barkeep, somebody paid first and followed through the curtain to the room, a night there
 *                            (the screen dark, the player's own words on it), hurts eased and the player steadied, and
 *                            out to the court again. ("What the fuck is this?????? Certainly not a brothel!!",
 *                            30 November, of a tin box with a stool in it.)
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownTinVisitTest, "Ashmarket.Town.TinVisit", GutTests::Flags)

bool FTownTinVisitTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace StoryTests;

	if (!AutomationOpenMap(TEXT("/Game/Town/Lvl_VelvetTin"), true))
	{
		AddError(TEXT("Could not open the Velvet Tin's court"));
		return false;
	}

	struct FBefore
	{
		FGutNeeds Needs;
		FGutLadderState Ladder;
		FTownStoryState Story;
		bool bStarted = false;
		bool bFailed = false;
	};

	TSharedRef<FBefore> Before = MakeShared<FBefore>();

	TArray<FScript::FStep> Steps;

	Steps.Add({ 0.3f, [Before]()
	{
		UGutGameInstance* Run = GetRun();

		Before->Needs = Run->Needs;
		Before->Ladder = Run->Ladder;
		Before->Story = Run->Story;
		Before->bStarted = Run->bLadderStarted;

		Run->bLadderStarted = true;
		Run->Ladder.Water = 5.0f;
		Run->Needs = FGutNeeds();
		Run->Needs.Hurt = 30.0f;

		StandOn(OnMap(-85.6f, 206.7f), 0.0f);
	}, [] { return IsStreetReady(); } });

	Steps.Add({ 0.3f, [this]()
	{
		TestTrue(TEXT("The front trailer's door is the way into the house"), GetTown()->GetPrompt().Contains(TEXT("house")));

		GetTown()->Interact();
	} });

	Steps.Add({ 3.6f, [this, Before]()
	{
		ATownGameMode* Town = GetTown();

		for (const TCHAR* Name : { TEXT("Dram"), TEXT("Marigold"), TEXT("Aster"), TEXT("Clover"), TEXT("Fennel"), TEXT("Rue"), TEXT("Yarrow") })
		{
			if (!TestTrue(*FString::Printf(TEXT("%s is in the house"), Name), Find(Name) != INDEX_NONE && Town->GetPeople()[Find(Name)] != nullptr))
			{
				Before->bFailed = true;
			}
		}

		TestTrue(TEXT("Nobody led is stood in the house"), Town->GetTowBody(0) == nullptr);

		GutTests::Screenshot(TEXT("tin_house_as_played_arriving"));

		const FTownPerson& Fennel = Town->GetPlace()->People[Find(TEXT("Fennel"))];

		StandOn(FVector2D(Fennel.Place.X - 60.0f, Fennel.Place.Y - 75.0f), 40.0f);
	}, [] { return IsStreetReady() && GetTown()->GetPlace()->GetFName() == FName("DA_Town_TinHouse"); } });

	Steps.Add({ 0.5f, [this, Before]()
	{
		if (Before->bFailed)
		{
			return;
		}

		ATownGameMode* Town = GetTown();

		Town->Interact();

		TestTrue(TEXT("It is Fennel who is spoken to"), Town->IsTalking() && Town->GetSpeaker().Equals(TEXT("Fennel"), ESearchCase::IgnoreCase));

		GutTests::Screenshot(TEXT("tin_house_as_played_fennel"));

		TestTrue(TEXT("Fennel can be asked for"), Say(TEXT("6 L")));
		TestTrue(TEXT("Five litres is not six: nothing is paid and nobody goes anywhere"), Town->GetMark(FName("water")) == 5 && Town->GetMark(FName("tin.with")) == 0 && !Town->IsPersonLed(Find(TEXT("Fennel"))));

		Town->Apply(TEXT("water+10"));

		TestTrue(TEXT("With the water, Fennel is paid first"), Say(TEXT("6 L")) && Town->GetMark(FName("water")) == 9 && Town->GetMark(FName("tin.with")) == 4);
		TestTrue(TEXT("and walks off to the room"), Town->IsPersonLed(Find(TEXT("Fennel"))));
	} });

	// (nobody else is gone with while one of them has been paid)
	Steps.Add({ 0.3f, [this, Before]()
	{
		if (Before->bFailed)
		{
			return;
		}

		ATownGameMode* Town = GetTown();

		if (Town->IsTalking())
		{
			Town->HandleBack();
		}

		const FTownPerson& Rue = Town->GetPlace()->People[Find(TEXT("Rue"))];

		StandOn(FVector2D(Rue.Place.X + 80.0f, Rue.Place.Y - 60.0f), -40.0f);
	} });

	Steps.Add({ 0.4f, [this, Before]()
	{
		if (Before->bFailed)
		{
			return;
		}

		ATownGameMode* Town = GetTown();

		Town->Interact();

		TestTrue(TEXT("Rue is not to be gone with while Fennel is paid for"), Town->IsTalking() && !Say(TEXT("12 L")) && Town->GetMark(FName("water")) == 9);

		if (Town->IsTalking())
		{
			Town->HandleBack();
		}
	} });

	// through the curtain after her, once she is there
	Steps.Add({ 0.4f, [this, Before]()
	{
		if (Before->bFailed)
		{
			return;
		}

		ATownGameMode* Town = GetTown();
		const AGutFighter* Fennel = Town->GetPeople()[Find(TEXT("Fennel"))];

		TestTrue(TEXT("Fennel stands in the room, past the curtain"), Fennel && Fennel->GetActorLocation().Y > OnMap(3.7f, 0.0f).Y);

		if (Fennel)
		{
			StandOn(FVector2D(Fennel->GetActorLocation().X - 75.0f, Fennel->GetActorLocation().Y - 55.0f), 50.0f);
		}
	}, [Before]() { return Before->bFailed || !GetTown()->IsPersonLed(Find(TEXT("Fennel"))); } });

	Steps.Add({ 0.6f, [this, Before]()
	{
		if (Before->bFailed)
		{
			return;
		}

		ATownGameMode* Town = GetTown();

		Town->Interact();

		GutTests::Screenshot(TEXT("tin_house_as_played_the_room"));

		TestTrue(TEXT("In the room Fennel says what she says there"), Town->IsTalking() && Town->GetSpeaker().Equals(TEXT("Fennel"), ESearchCase::IgnoreCase) && Town->GetWords().Contains(TEXT("Face down")));
		TestTrue(TEXT("The night can be stayed"), Say(TEXT("Stay")));

		const FGutNeeds& Needs = GetRun()->Needs;

		TestTrue(TEXT("A night eases what hurt and steadies the player"), Needs.Hurt == 0.0f && Needs.bComposed && FMath::IsNearlyEqual(Needs.GetWind(), 1.10f));
		TestTrue(TEXT("It is marked: nobody is waited for, and Fennel is known a little better"), Town->GetMark(FName("tin.with")) == 0 && Town->GetMark(FName("tin.fennel")) == 8 && Town->GetMark(FName("tin.nights")) == 1);
		TestTrue(TEXT("The screen goes dark on it, with the player's own words"), Town->GetDarkWords().Contains(TEXT("Fennel")));
	} });

	Steps.Add({ 1.5f, [this, Before]()
	{
		if (!Before->bFailed)
		{
			TestTrue(TEXT("It is dark"), GetTown()->GetDark() > 0.95f);

			GutTests::Screenshot(TEXT("tin_house_as_played_the_night"));
		}
	} });

	Steps.Add({ 0.5f, [this, Before]()
	{
		if (Before->bFailed)
		{
			return;
		}

		TestTrue(TEXT("Fennel has gone back to the floor, or is on her way"), GetTown()->IsPersonLed(Find(TEXT("Fennel"))) || GetTown()->GetPeople()[Find(TEXT("Fennel"))]->GetActorLocation().Y < OnMap(3.7f, 0.0f).Y);

		StandOn(OnMap(-5.6f, -2.1f), 180.0f);
	}, [Before]() { return Before->bFailed || GetTown()->GetDark() <= 0.0f; } });

	Steps.Add({ 0.4f, [this, Before]()
	{
		if (!Before->bFailed)
		{
			TestTrue(*FString::Printf(TEXT("The door behind is the court (\"%s\")"), *GetTown()->GetPrompt()), GetTown()->GetPrompt().Contains(TEXT("court")));

			GetTown()->Interact();
		}
	} });

	Steps.Add({ 0.4f, [this, Before]()
	{
		if (!Before->bFailed)
		{
			TestTrue(TEXT("Steadied follows the player out"), GetRun()->Needs.bComposed && GetTown()->GetNeeds().Last().Words == TEXT("composed"));

			GetRun()->Needs.AfterFight(0.0f);

			TestFalse(TEXT("A fight of the player's own spends it"), GetRun()->Needs.bComposed);
		}

		GetRun()->Needs = Before->Needs;
		GetRun()->Ladder = Before->Ladder;
		GetRun()->Story = Before->Story;
		GetRun()->bLadderStarted = Before->bStarted;
	}, [Before]() { return Before->bFailed || (IsStreetReady() && GetTown()->GetPlace()->GetFName() == FName("DA_Town_VelvetTin")); } });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownMarksTest, "Ashmarket.Town.Marks", GutTests::Flags)

bool FTownMarksTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;

	if (!AutomationOpenMap(StoryTests::MapPath, true))
	{
		AddError(TEXT("Could not open Main Street's level"));
		return false;
	}

	TSharedRef<StoryTests::FKept> Kept = MakeShared<StoryTests::FKept>();

	TArray<FScript::FStep> Steps;

	Steps.Add({ 0.5f, [this, Kept]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		Kept->bLadder = Run->bLadderStarted;
		Kept->Ladder = Run->Ladder;
		Kept->RungStart = Run->LadderAtRungStart;
		Kept->Story = Run->Story;
		Kept->Bag = Run->Bag;

		Run->Story = FTownStoryState();
		Run->bLadderStarted = true;
		Run->Ladder.Water = 40.0f;

		TestTrue(TEXT("The town's story is written down where the game reads it"), Town->GetStory() != nullptr && Town->GetStory()->Factions.Num() == 5);

		TestEqual(TEXT("A mark nobody has touched is nought"), Town->GetMark(FName("w9")), 0);
		TestEqual(TEXT("Trust begins where the story says"), Town->GetMark(FName("trust")), 40);
		TestEqual(TEXT("Water is what is held"), Town->GetMark(FName("water")), 40);

		TestTrue(TEXT("Nothing asked always holds"), Town->Holds(TEXT("")));
		TestTrue(TEXT("A mark at nought is not"), Town->Holds(TEXT("!w9")) && !Town->Holds(TEXT("w9")));
		TestTrue(TEXT("Figures are compared"), Town->Holds(TEXT("water>=40 water<41 trust=40 trust!=41 trust>39 trust<=40")));

		FString Lacking;

		TestTrue(TEXT("And what is lacking is named"), !Town->Holds(TEXT("trust=40 water>=41 w9"), &Lacking) && Lacking == TEXT("water>=41"));
		TestTrue(TEXT("Either of two will do"), Town->Holds(TEXT("w9=3|trust=40")) && !Town->Holds(TEXT("w9=3|trust=41")));

		const FString Told = Town->Apply(TEXT("st.wardens+10 st.freetags-5 water-30 w9=2 bag.splint+1 trust+2"));

		TestEqual(TEXT("Standing goes up"), Town->GetMark(FName("st.wardens")), 10);
		TestEqual(TEXT("And down"), Town->GetMark(FName("st.freetags")), -5);
		TestEqual(TEXT("Water is paid"), Town->GetMark(FName("water")), 10);
		TestEqual(TEXT("A mark is set"), Town->GetMark(FName("w9")), 2);
		TestEqual(TEXT("Something is put in the bag"), Run->GetBagCount(FName("splint")), Kept->Bag.ContainsByPredicate([](const FGutBagItem& Item) { return Item.Good == FName("splint"); }) ? Run->GetBagCount(FName("splint")) : 1);
		TestTrue(*FString::Printf(TEXT("The player is told who thinks what of it, and what was paid (%s)"), *Told), Told.Contains(TEXT("The Wardens +10")) && Told.Contains(TEXT("The Free Tags")) && Told.Contains(TEXT("30 L paid: you hold 10")));

		Town->Apply(TEXT("water-500 st.wardens+500 heat+9 fear-3"));

		TestEqual(TEXT("Water is never taken below nothing"), Town->GetMark(FName("water")), 0);
		TestEqual(TEXT("Standing stops at a hundred"), Town->GetMark(FName("st.wardens")), 100);
		TestEqual(TEXT("Heat stops at five"), Town->GetMark(FName("heat")), 5);
		TestEqual(TEXT("Fear stops at nought"), Town->GetMark(FName("fear")), 0);

		Town->Thrown = 3;
		Town->Apply(TEXT("w9.roll=?4"));
		Town->Thrown.Reset();

		TestEqual(TEXT("A throw can be fixed for a test"), Town->GetMark(FName("w9.roll")), 3);

		TestEqual(TEXT("Hunted at fifty under"), ATownGameMode::GetStandingWord(-50), FString(TEXT("hunted by them")));
		TestEqual(TEXT("Trusted at twenty"), ATownGameMode::GetStandingWord(20), FString(TEXT("trusted with work")));

		Run->bLadderStarted = Kept->bLadder;
		Run->Ladder = Kept->Ladder;
		Run->LadderAtRungStart = Kept->RungStart;
		Run->Story = Kept->Story;
		Run->Bag = Kept->Bag;
	}, []() { return IsStreetReady(); } });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownGateDutyTest, "Ashmarket.Town.GateDuty", GutTests::Flags)

bool FTownGateDutyTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace StoryTests;

	if (!AutomationOpenMap(StoryTests::MapPath, true))
	{
		AddError(TEXT("Could not open Main Street's level"));
		return false;
	}

	TSharedRef<FKept> Kept = MakeShared<FKept>();

	// the head of the foot lane, looking down it at the tunnel
	const FVector2D LaneHead = OnMap(1.75f, 7.5f);

	TArray<FScript::FStep> Steps;

	// somebody with a fighter's 40 L, whom the town knows nothing about
	Steps.Add({ 0.5f, [this, Kept]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		Kept->bLadder = Run->bLadderStarted;
		Kept->Ladder = Run->Ladder;
		Kept->RungStart = Run->LadderAtRungStart;
		Kept->Story = Run->Story;
		Kept->Bag = Run->Bag;

		Run->Story = FTownStoryState();
		Run->Bag.Reset();
		Run->bLadderStarted = true;
		Run->Ladder.Water = 40.0f;

		// nobody is found out by the book tonight
		Town->Thrown = 3;

		const int32 Rook = Find(TEXT("Sergeant Rook"));

		TestTrue(TEXT("Sergeant Rook is at the tally desk"), Town->GetPeople().IsValidIndex(Rook) && Town->GetPeople()[Rook] != nullptr);

		for (const TCHAR* Comer : { TEXT("A hauler"), TEXT("A woman with no litre"), TEXT("A collector"), TEXT("A cart hand") })
		{
			TestTrue(*FString::Printf(TEXT("%s is not in the yard before the shift"), Comer), Town->GetPeople().IsValidIndex(Find(Comer)) && Town->GetPeople()[Find(Comer)] == nullptr);
		}

		TestTrue(TEXT("Nor is Calla Wynn, anywhere"), !Town->GetPeople()[Find(TEXT("Calla Wynn"), TEXT("w1.q=4"))] && !Town->GetPeople()[Find(TEXT("Calla Wynn"), TEXT("wynn=2"))] && !Town->GetPeople()[Find(TEXT("Calla Wynn"), TEXT("wynn=3"))]);

		const FVector Desk = Town->GetPlace()->People[Rook].Place;

		// across the tally desk from him
		StandOn(FVector2D(Desk.X - 185.0f, Desk.Y), 0.0f);
	}, []() { return IsStreetReady(); } });

	// (the camera follows a moment behind whoever is stood somewhere else: the pictures wait for it)
	Steps.Add({ 1.2f, [this]()
	{
		ATownGameMode* Town = GetTown();

		const int32 Rook = Find(TEXT("Sergeant Rook"));

		Town->Tick(0.0f);

		TestEqual(TEXT("Rook is who is in reach"), Town->GetPersonInReach(), Rook);

		Town->Interact();

		TestTrue(*FString::Printf(TEXT("He offers the shift (%s)"), *Town->GetWords()), Town->GetWords().Contains(TEXT("reader short")));
		TestEqual(TEXT("And there are three things to say to it"), Town->GetAnswers().Num(), 3);

		GutTests::Screenshot(TEXT("50_rook_offers_the_shift"));
	} });

	Steps.Add({ 0.4f, [this]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		TestTrue(TEXT("It can be asked about"), Say(TEXT("What is the work")));
		TestTrue(TEXT("And he says what it is"), Town->GetWords().Contains(TEXT("No tag is property")));
		TestEqual(TEXT("With the same three things still to say"), Town->GetAnswers().Num(), 3);

		TestTrue(TEXT("It can be taken"), Say(TEXT("I will stand it")));
		TestTrue(TEXT("And he says where to stand"), Town->GetWords().Contains(TEXT("Foot lane")));
		TestEqual(TEXT("The work is in hand"), Town->GetMark(FName("w1")), 2);
		TestEqual(TEXT("And is not offered again in the same breath"), Town->GetAnswers().Num(), 0);

		Town->Interact();

		TestFalse(TEXT("The talk ends there"), Town->IsTalking());
		TestTrue(TEXT("It is written down"), Run->Story.Journal.Num() == 1);
	} });

	// the first of them comes up the tunnel, and is read
	const auto At = [](const TCHAR* Name, const TCHAR* When = TEXT(""))
	{
		return [Name, When]() { return IsStreetReady() && IsStanding(Find(Name, When)); };
	};

	Steps.Add({ 0.4f, [this, LaneHead]()
	{
		ATownGameMode* Town = GetTown();

		StandOn(LaneHead, 180.0f);
		Town->Tick(0.0f);

		TestEqual(TEXT("The hauler is who is in reach at the head of the lane"), Town->GetPersonInReach(), Find(TEXT("A hauler")));

		GutTests::Screenshot(TEXT("51_the_first_up_the_lane"));

		Town->Interact();

		TestTrue(TEXT("What the tag looks like is written under what he says"), Town->GetTalkNote().Contains(TEXT("one clean blow")));
		TestTrue(TEXT("He is sent through"), Say(TEXT("One litre")));
		TestEqual(TEXT("A litre is in the tin"), Town->GetMark(FName("w1.toll")), 1);
		TestTrue(TEXT("And he walks on"), Town->IsPersonLed(Find(TEXT("A hauler"))));

		Town->Interact();

		TestFalse(TEXT("With nothing more to be said to him"), Town->IsTalking());
	}, At(TEXT("A hauler")) });

	// the second has no litre: it is put in for her
	Steps.Add({ 0.4f, [this, LaneHead]()
	{
		ATownGameMode* Town = GetTown();

		StandOn(LaneHead, 180.0f);
		Town->Tick(0.0f);
		Town->Interact();

		TestEqual(TEXT("There are three ways with somebody who cannot pay"), Town->GetAnswers().Num(), 3);
		TestTrue(TEXT("Her litre is paid for her"), Say(TEXT("I will put your litre in")));
		TestEqual(TEXT("Out of the reader's own water"), Town->GetMark(FName("water")), 39);
		TestEqual(TEXT("Which the town thinks the better of"), Town->GetMark(FName("trust")), 41);

		Town->Interact();
	}, At(TEXT("A woman with no litre")) });

	// the third does not mean to pay, and does
	Steps.Add({ 0.4f, [this, LaneHead]()
	{
		ATownGameMode* Town = GetTown();

		StandOn(LaneHead, 180.0f);
		Town->Tick(0.0f);
		Town->Interact();

		TestTrue(TEXT("The collector is made to pay"), Say(TEXT("The post takes a litre")));
		TestEqual(TEXT("And the Chainmen think the less of whoever made him"), Town->GetMark(FName("st.chainmen")), -2);

		Town->Interact();
	}, At(TEXT("A collector")) });

	// the fourth is Calla Wynn, with a tag struck twice
	Steps.Add({ 0.4f, [this, LaneHead]()
	{
		ATownGameMode* Town = GetTown();

		StandOn(LaneHead, 180.0f);
		Town->Tick(0.0f);
		Town->Interact();

		TestTrue(TEXT("The forgery is written under what she says"), Town->GetTalkNote().Contains(TEXT("forgery")));
		TestEqual(TEXT("There are five things to do about it"), Town->GetAnswers().Num(), 5);

		GutTests::Screenshot(TEXT("52_calla_wynn_and_a_tag_struck_twice"));
	}, At(TEXT("Calla Wynn"), TEXT("w1.q=4")) });

	Steps.Add({ 0.4f, [this]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		// with too little, buying her a tag is refused and said why, and nothing is changed
		Run->Ladder.Water = 12.0f;

		TestTrue(TEXT("Buying her a tag can be asked for with too little"), Say(TEXT("I will buy you a real one")));
		TestTrue(*FString::Printf(TEXT("And it is said what it takes (%s)"), *Town->GetTalkNote()), Town->GetTalkNote().Contains(TEXT("That takes 30 L. You hold 12.")));
		TestEqual(TEXT("With nothing done"), Town->GetMark(FName("wynn")), 0);
		TestTrue(TEXT("And the talk still where it was"), Town->IsTalking() && Town->GetAnswers().Num() == 5);

		Run->Ladder.Water = 39.0f;

		TestTrue(TEXT("With enough, it is done"), Say(TEXT("I will buy you a real one")));
		TestEqual(TEXT("Thirty litres of the reader's own"), Town->GetMark(FName("water")), 9);
		TestEqual(TEXT("She is tagged"), Town->GetMark(FName("wynn")), 2);
		TestTrue(TEXT("And says so"), Town->GetWords().Contains(TEXT("Thirty litres")));
		TestTrue(*FString::Printf(TEXT("What was paid is written under it (%s)"), *Town->GetTalkNote()), Town->GetTalkNote().Contains(TEXT("30 L paid: you hold 9")));

		Town->Interact();

		TestFalse(TEXT("She goes on up the street"), Town->IsTalking());
	} });

	// and the last
	Steps.Add({ 0.4f, [this, LaneHead]()
	{
		ATownGameMode* Town = GetTown();

		StandOn(LaneHead, 180.0f);
		Town->Tick(0.0f);
		Town->Interact();

		TestTrue(TEXT("The cart hand is sent through"), Say(TEXT("One litre")));
		TestEqual(TEXT("Five litres are in the tin"), Town->GetMark(FName("w1.toll")), 5);
		TestEqual(TEXT("And nobody is left to come"), Town->GetMark(FName("w1.q")), 6);

		Town->Interact();
	}, At(TEXT("A cart hand")) });

	// the count is taken to Rook, and he pays
	Steps.Add({ 1.0f, [this]()
	{
		ATownGameMode* Town = GetTown();

		const int32 Rook = Find(TEXT("Sergeant Rook"));
		const FVector Desk = Town->GetPlace()->People[Rook].Place;

		StandOn(FVector2D(Desk.X - 185.0f, Desk.Y), 0.0f);
		Town->Tick(0.0f);
		Town->Interact();

		TestTrue(*FString::Printf(TEXT("He asks for the count (%s)"), *Town->GetWords()), Town->GetWords().Contains(TEXT("Count")));
		TestEqual(TEXT("And there is one true thing to tell him"), Town->GetAnswers().Num(), 1);
		TestTrue(TEXT("The tin is right"), Say(TEXT("the tin is right")));
		TestEqual(TEXT("A fifth of it is the reader's"), Town->GetMark(FName("water")), 14);
		TestEqual(TEXT("Nothing is offered while he goes on"), Town->GetAnswers().Num(), 0);

		Town->Interact();

		TestTrue(*FString::Printf(TEXT("He says what he makes of the tag that was bought (%s)"), *Town->GetWords()), Town->GetWords().Contains(TEXT("no line for that")));
		TestEqual(TEXT("And pays the shift"), Town->GetMark(FName("water")), 39);
		TestEqual(TEXT("The Wardens know the reader now"), Town->GetMark(FName("st.wardens")), 10);
		TestEqual(TEXT("The work is done"), Town->GetMark(FName("w1")), 100);

		GutTests::Screenshot(TEXT("53_rook_pays_the_shift"));
	} });

	Steps.Add({ 0.4f, [this]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		const int32 Rook = Find(TEXT("Sergeant Rook"));
		const FVector Desk = Town->GetPlace()->People[Rook].Place;

		Town->Interact();

		TestFalse(TEXT("And that is the end of it"), Town->IsTalking());
		TestTrue(*FString::Printf(TEXT("What it came to stays up in the street (%s)"), *Town->GetNotice()), Town->GetNotice().Contains(TEXT("The Wardens +10")));

		// the bag has the work in it, how the player stands, and what it has done
		const TArray<FTownBagLine> Bag = Town->GetBagLines();

		const FTownBagLine* Work = Bag.FindByPredicate([](const FTownBagLine& Line) { return Line.Name == TEXT("Gate duty"); });
		const FTownBagLine* Standing = Bag.FindByPredicate([](const FTownBagLine& Line) { return Line.Name == TEXT("The Wardens"); });

		TestTrue(TEXT("The work is in the bag, done"), Work && Work->Count == TEXT("done") && !Work->About.IsEmpty() && Work->About[0].Contains(TEXT("stood the shift")));
		TestTrue(TEXT("And how the player stands with the Wardens"), Standing && Standing->Count == TEXT("+10") && Standing->Detail == TEXT("known to them"));
		TestTrue(TEXT("And the Chainmen, who were made to pay"), Bag.ContainsByPredicate([](const FTownBagLine& Line) { return Line.Name == TEXT("The Chainmen") && Line.Count == TEXT("-2"); }));
		TestTrue(*FString::Printf(TEXT("The player's own account has it all (%d lines)"), Run->Story.Journal.Num()), Run->Story.Journal.Num() == 3);

		// afterwards he has other words
		StandOn(FVector2D(Desk.X - 185.0f, Desk.Y), 0.0f);
		Town->Tick(0.0f);
		Town->Interact();

		TestTrue(TEXT("Rook speaks of the next work"), Town->GetWords().Contains(TEXT("Row's cut")));

		// (which he now has to give: it is left for another night)
		Town->HandleBack();

		TestFalse(TEXT("And can be left"), Town->IsTalking());
	} });

	// the town remembers: she is on Main Street, tagged, and pays it back
	Steps.Add({ 1.0f, [this, Kept]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		const int32 Wynn = Find(TEXT("Calla Wynn"), TEXT("wynn=2"));

		TestTrue(TEXT("Calla Wynn is up the street, working"), Town->GetPeople().IsValidIndex(Wynn) && Town->GetPeople()[Wynn] != nullptr);
		TestTrue(TEXT("And is not held on the Block or hiding at a fire"), !Town->GetPeople()[Find(TEXT("Calla Wynn"), TEXT("wynn=3"))]);

		if (Town->GetPeople().IsValidIndex(Wynn) && Town->GetPeople()[Wynn])
		{
			const FVector Hers = Town->GetPlace()->People[Wynn].Place;

			StandOn(FVector2D(Hers.X, Hers.Y - 150.0f), 90.0f);
			Town->Tick(0.0f);

			TestEqual(TEXT("She is who is in reach"), Town->GetPersonInReach(), Wynn);

			Town->Interact();

			TestTrue(TEXT("She has a splint for whoever bought her a name"), Run->GetBagCount(FName("splint")) == 1);

			Town->Interact();

			StandOn(FVector2D(Hers.X, Hers.Y - 150.0f), 90.0f);
			Town->Tick(0.0f);
			Town->Interact();

			TestTrue(TEXT("Once"), Run->GetBagCount(FName("splint")) == 1 && Town->GetWords().Contains(TEXT("before you go to the cutter")));

			Town->Interact();
		}

		Town->Thrown.Reset();

		Run->bLadderStarted = Kept->bLadder;
		Run->Ladder = Kept->Ladder;
		Run->LadderAtRungStart = Kept->RungStart;
		Run->Story = Kept->Story;
		Run->Bag = Kept->Bag;
	} });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownGateDutyEndsTest, "Ashmarket.Town.GateDutyEnds", GutTests::Flags)

bool FTownGateDutyEndsTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace StoryTests;

	if (!AutomationOpenMap(StoryTests::MapPath, true))
	{
		AddError(TEXT("Could not open Main Street's level"));
		return false;
	}

	TSharedRef<FKept> Kept = MakeShared<FKept>();

	const FVector2D LaneHead = OnMap(1.75f, 7.5f);

	// how one telling of the count to Rook comes out: the shift stood, the marks as given, a throw of the book's die
	struct FEnd
	{
		const TCHAR* Name;

		/** The marks as they stand when the last has come up */
		const TCHAR* Stood;

		int32 Throw;

		/** What Rook says last, what he pays in all, and where the Wardens stand afterwards */
		const TCHAR* Says;
		int32 Paid;
		int32 Wardens;
	};

	static const FEnd Ends[] =
	{
		{ TEXT("held by the book"), TEXT("wynn=1"), 3, TEXT("doubled stamp"), 38, 10 },
		{ TEXT("waved through, and the book does not find it"), TEXT("wynn=3"), 3, TEXT("Five and five"), 30, 10 },
		{ TEXT("waved through, and the book finds it"), TEXT("wynn=3"), 1, TEXT("I count heads"), 30, 5 },
		{ TEXT("held, with the tin short"), TEXT("wynn=4 w1.short=2"), 3, TEXT("doubled stamp"), 33, 10 },
	};

	TArray<FScript::FStep> Steps;

	Steps.Add({ 0.5f, [Kept]()
	{
		UGutGameInstance* Run = GetRun();

		Kept->bLadder = Run->bLadderStarted;
		Kept->Ladder = Run->Ladder;
		Kept->RungStart = Run->LadderAtRungStart;
		Kept->Story = Run->Story;
		Kept->Bag = Run->Bag;

		const ATownGameMode* Town = GetTown();
		const FVector Desk = Town->GetPlace()->People[Find(TEXT("Sergeant Rook"))].Place;

		StandOn(FVector2D(Desk.X - 185.0f, Desk.Y), 0.0f);
	}, []() { return IsStreetReady(); } });

	for (const FEnd& End : Ends)
	{
		Steps.Add({ 0.6f, [this, End]()
		{
			ATownGameMode* Town = GetTown();
			UGutGameInstance* Run = GetRun();

			Run->Story = FTownStoryState();
			Run->bLadderStarted = true;
			Run->Ladder.Water = 0.0f;

			Town->Apply(FString(TEXT("w1=2 w1.q=6 ")) + End.Stood);
			Town->Thrown = End.Throw;

			Town->Tick(0.0f);
			Town->Interact();

			TestTrue(*FString::Printf(TEXT("%s: he asks for the count"), End.Name), Town->GetWords().Contains(TEXT("Count")));
			TestEqual(*FString::Printf(TEXT("%s: there is one true thing to tell him"), End.Name), Town->GetAnswers().Num(), 1);

			// the count, and then he goes on for as long as he has anything to say
			Town->HandleMenuInput(EGutMenuInput::Confirm);

			FString Last;

			for (int32 i = 0; i < 6 && Town->IsTalking(); ++i)
			{
				Last = Town->GetWords();
				Town->Interact();
			}

			TestFalse(*FString::Printf(TEXT("%s: the talk comes to an end"), End.Name), Town->IsTalking());
			TestTrue(*FString::Printf(TEXT("%s: the last thing he says is the right one (%s)"), End.Name, *Last), Last.Contains(End.Says));
			TestEqual(*FString::Printf(TEXT("%s: what he pays"), End.Name), Town->GetMark(FName("water")), End.Paid);
			TestEqual(*FString::Printf(TEXT("%s: where the Wardens stand"), End.Name), Town->GetMark(FName("st.wardens")), End.Wardens);
			TestEqual(*FString::Printf(TEXT("%s: the work is done"), End.Name), Town->GetMark(FName("w1")), 100);
			TestEqual(*FString::Printf(TEXT("%s: one line of it is written down"), End.Name), Run->Story.Journal.Num(), 1);

			Town->Thrown.Reset();
		} });
	}

	// and on the lane itself: held by the book she is walked off to the post, and is gone; her water taken first, she can still be let through
	Steps.Add({ 0.5f, [this, LaneHead]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		Run->Story = FTownStoryState();
		Run->Ladder.Water = 5.0f;

		Town->Apply(TEXT("w1=2 w1.q=4"));

		StandOn(LaneHead, 180.0f);
	} });

	Steps.Add({ 0.4f, [this]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		const int32 Wynn = Find(TEXT("Calla Wynn"), TEXT("w1.q=4"));

		Town->Tick(0.0f);

		TestEqual(TEXT("She is who is in reach at the head of the lane"), Town->GetPersonInReach(), Wynn);

		Town->Interact();

		TestTrue(TEXT("Her water can be taken"), Say(TEXT("Twelve litres, you said")));
		TestEqual(TEXT("It is taken"), Town->GetMark(FName("water")), 17);
		TestEqual(TEXT("And the town thinks the less of whoever took it"), Town->GetMark(FName("trust")), 38);
		TestEqual(TEXT("Then there are two things left to do with her"), Town->GetAnswers().Num(), 2);

		GutTests::Screenshot(TEXT("55_her_water_taken"));

		TestTrue(TEXT("She can be held all the same"), Say(TEXT("No tag means property")));
		TestEqual(TEXT("She is held, robbed"), Town->GetMark(FName("wynn")), 4);
		TestEqual(TEXT("The Chainmen think the better of it"), Town->GetMark(FName("st.chainmen")), 5);
		TestEqual(TEXT("And the Free Tags the worse"), Town->GetMark(FName("st.freetags")), -5);
		TestTrue(TEXT("She is walked off to the post"), Town->IsPersonLed(Wynn));
		TestTrue(TEXT("And says what she thinks of it"), Town->GetWords().Contains(TEXT("of course")));
		TestEqual(TEXT("With nothing left to say to her"), Town->GetAnswers().Num(), 0);

		Town->Interact();

		TestFalse(TEXT("The talk is over"), Town->IsTalking());
		TestEqual(TEXT("Two lines of it are written down"), Run->Story.Journal.Num(), 2);
	}, []() { return IsStreetReady() && IsStanding(Find(TEXT("Calla Wynn"), TEXT("w1.q=4"))); } });

	// she is gone from the yard when she has been walked to the post
	Steps.Add({ 0.3f, [this, Kept]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		TestTrue(TEXT("She is gone from the lane"), Town->GetPeople()[Find(TEXT("Calla Wynn"), TEXT("w1.q=4"))] == nullptr);

		Run->bLadderStarted = Kept->bLadder;
		Run->Ladder = Kept->Ladder;
		Run->LadderAtRungStart = Kept->RungStart;
		Run->Story = Kept->Story;
		Run->Bag = Kept->Bag;
	}, []() { return IsStreetReady() && GetTown()->GetPeople()[Find(TEXT("Calla Wynn"), TEXT("w1.q=4"))] == nullptr; } });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownTheCutTest, "Ashmarket.Town.TheCut", GutTests::Flags)

bool FTownTheCutTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace StoryTests;

	if (!AutomationOpenMap(StoryTests::MapPath, true))
	{
		AddError(TEXT("Could not open Main Street's level"));
		return false;
	}

	TSharedRef<FKept> Kept = MakeShared<FKept>();

	const auto In = [](const TCHAR* Name)
	{
		return [Name]() { return IsStreetReady() && GetTown()->GetPlace() && GetTown()->GetPlace()->Name == Name; };
	};

	// walks to another place of the town, arriving by one of its ways in
	const auto GoTo = [](const TCHAR* Level, const TCHAR* Arrive)
	{
		UGutGameInstance* Run = GetRun();

		Run->TownArrive = FName(Arrive);
		Run->TownStood.Reset();

		UGameplayStatics::OpenLevel(GetTown(), FName(Level), true);
	};

	// stands the player in reach of somebody, a little way off toward a side of them
	const auto StandWith = [](const TCHAR* Name, const FVector2D& Off)
	{
		const ATownGameMode* Town = GetTown();
		const int32 Who = Find(Name);

		if (Who != INDEX_NONE)
		{
			const FVector Theirs = Town->GetPlace()->People[Who].Place;

			StandOn(FVector2D(Theirs.X + Off.X, Theirs.Y + Off.Y), FVector(-Off.X, -Off.Y, 0.0f).Rotation().Yaw);
		}

		return Who;
	};

	TArray<FScript::FStep> Steps;

	// somebody who has stood the gate shift, with 20 L
	Steps.Add({ 0.5f, [Kept, StandWith]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		Kept->bLadder = Run->bLadderStarted;
		Kept->Ladder = Run->Ladder;
		Kept->RungStart = Run->LadderAtRungStart;
		Kept->Story = Run->Story;
		Kept->Bag = Run->Bag;

		Run->bStreetForced = true;
		Run->Story = FTownStoryState();
		Run->bLadderStarted = true;
		Run->Ladder.Water = 20.0f;

		Town->Apply(TEXT("w1=100 wynn=2 st.wardens=10"));

		StandWith(TEXT("Sergeant Rook"), FVector2D(-185.0f, 0.0f));
	}, In(TEXT("Main Street")) });

	Steps.Add({ 1.0f, [this, GoTo]()
	{
		ATownGameMode* Town = GetTown();

		Town->Tick(0.0f);
		Town->Interact();

		TestTrue(*FString::Printf(TEXT("With the shift stood, Rook has the Row's cut to be collected (%s)"), *Town->GetWords()), Town->GetWords().Contains(TEXT("The Row's cut is due")));
		TestTrue(TEXT("Where the Row is can be asked"), Say(TEXT("Where is the Row")) && Town->GetWords().Contains(TEXT("under the overpass")));
		TestTrue(TEXT("It is taken"), Say(TEXT("I will collect it")) && Town->GetMark(FName("w2")) == 2);

		Town->Interact();

		TestFalse(TEXT("And the talk ends"), Town->IsTalking());

		GoTo(TEXT("/Game/Town/Lvl_RotgutRow"), TEXT("from_pool_street"));
	} });

	// the Row: The Sump pays
	Steps.Add({ 0.8f, [this, StandWith]()
	{
		const ATownGameMode* Town = GetTown();

		TestTrue(TEXT("The three who keep the bars are on the Row"), Find(TEXT("Big Lottie")) != INDEX_NONE && Find(TEXT("Fen")) != INDEX_NONE && Find(TEXT("Mash")) != INDEX_NONE
			&& Town->GetPeople()[Find(TEXT("Big Lottie"))] && Town->GetPeople()[Find(TEXT("Fen"))] && Town->GetPeople()[Find(TEXT("Mash"))]);
		TestTrue(TEXT("And nobody has Tarp Nine but Fen"), !Town->GetPeople()[Find(TEXT("A new keeper"))]);

		StandWith(TEXT("Big Lottie"), FVector2D(0.0f, 140.0f));
	}, In(TEXT("Rotgut Row")) });

	Steps.Add({ 1.0f, [this, StandWith]()
	{
		ATownGameMode* Town = GetTown();

		Town->Tick(0.0f);

		TestEqual(TEXT("Big Lottie, up on the lip, is in reach of somebody in the furrow"), Town->GetPersonInReach(), Find(TEXT("Big Lottie")));

		Town->Interact();

		TestTrue(*FString::Printf(TEXT("She has the cut ready (%s)"), *Town->GetWords()), Town->GetWords().Contains(TEXT("post's cut")));

		GutTests::Screenshot(TEXT("57_big_lottie_and_the_cut"));
	} });

	Steps.Add({ 0.4f, [this, StandWith]()
	{
		ATownGameMode* Town = GetTown();

		TestTrue(TEXT("Twelve from The Sump"), Say(TEXT("Twelve")) && Town->GetMark(FName("w2.sump")) == 1 && Town->GetMark(FName("w2.cut")) == 12);
		TestEqual(TEXT("It is the post's water, and not the player's"), Town->GetMark(FName("water")), 20);

		Town->Interact();

		StandWith(TEXT("Mash"), FVector2D(-170.0f, 0.0f));
	} });

	// Detention pays; Tarp Nine has been robbed
	Steps.Add({ 1.0f, [this, StandWith]()
	{
		ATownGameMode* Town = GetTown();

		Town->Tick(0.0f);
		Town->Interact();

		TestTrue(TEXT("Twelve from Detention"), Say(TEXT("Twelve")) && Town->GetMark(FName("w2.det")) == 1 && Town->GetMark(FName("w2.cut")) == 24);

		Town->Interact();

		StandWith(TEXT("Fen"), FVector2D(0.0f, 140.0f));
	} });

	Steps.Add({ 1.0f, [this]()
	{
		ATownGameMode* Town = GetTown();

		Town->Tick(0.0f);
		Town->Interact();

		TestTrue(*FString::Printf(TEXT("Fen has been robbed (%s)"), *Town->GetWords()), Town->GetWords().Contains(TEXT("took the tin")) && Town->GetMark(FName("w2.fen")) == 1);
		TestEqual(TEXT("There are four things to do about it"), Town->GetAnswers().Num(), 4);

		GutTests::Screenshot(TEXT("57_fen_has_been_robbed"));
	} });

	Steps.Add({ 0.4f, [this, StandWith]()
	{
		ATownGameMode* Town = GetTown();

		TestTrue(TEXT("Who took it can be asked"), Say(TEXT("Who took it")) && Town->GetMark(FName("w2.asked")) == 1 && Town->GetWords().Contains(TEXT("Ask Mash")));

		Town->HandleBack();

		TestFalse(TEXT("And Fen left, with nothing settled"), Town->IsTalking() || Town->GetMark(FName("w2.nine")) != 0);

		StandWith(TEXT("Mash"), FVector2D(-170.0f, 0.0f));
	} });

	// Mash saw who; he is at the gate
	Steps.Add({ 1.0f, [this, GoTo]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		Town->Tick(0.0f);
		Town->Interact();

		TestTrue(*FString::Printf(TEXT("Mash says who it was (%s)"), *Town->GetWords()), Town->GetWords().Contains(TEXT("A vest with plates in it")) && Town->GetMark(FName("w2.knows")) == 1);
		TestEqual(TEXT("It is written down"), Run->Story.Journal.Num(), 2);

		Town->Interact();

		GoTo(TEXT("/Game/Town/Lvl_MainStreet"), TEXT("from_square"));
	} });

	Steps.Add({ 0.8f, [StandWith]()
	{
		StandWith(TEXT("Lane Warden"), FVector2D(180.0f, 0.0f));
	}, In(TEXT("Main Street")) });

	Steps.Add({ 1.0f, [this, StandWith]()
	{
		ATownGameMode* Town = GetTown();

		Town->Tick(0.0f);

		TestEqual(TEXT("The Warden on the wagon lane is in reach"), Town->GetPersonInReach(), Find(TEXT("Lane Warden")));

		Town->Interact();

		TestTrue(*FString::Printf(TEXT("He knows why he is being spoken to (%s)"), *Town->GetWords()), Town->GetWords().Contains(TEXT("Fen's tin")));
		TestTrue(TEXT("He hands it over"), Say(TEXT("Hand over the twelve")) && Town->GetMark(FName("w2.nine")) == 3 && Town->GetMark(FName("w2.cut")) == 36);

		Town->Interact();

		StandWith(TEXT("Sergeant Rook"), FVector2D(-185.0f, 0.0f));
	} });

	// the count: Rook is told whose vest it came out of
	Steps.Add({ 1.0f, [this]()
	{
		ATownGameMode* Town = GetTown();

		Town->Tick(0.0f);
		Town->Interact();

		TestTrue(TEXT("Rook asks for the count"), Town->GetWords().Contains(TEXT("Count")));
		// (and "Something else.", which goes on to whatever other work he has)
		TestEqual(TEXT("There are three things that could be told him"), Town->GetAnswers().FilterByPredicate([](const FString& Answer) { return Answer != TEXT("Something else."); }).Num(), 3);
		TestTrue(TEXT("He is told who"), Say(TEXT("your own man's vest")) && Town->GetWords().Contains(TEXT("Off my own shift")));
		TestEqual(TEXT("He pays the walk"), Town->GetMark(FName("water")), 65);
		TestEqual(TEXT("And thinks the better of who told him"), Town->GetMark(FName("st.wardens")), 25);
		TestTrue(TEXT("The work is done, and a coat lent"), Town->GetMark(FName("w2")) == 100 && Town->GetMark(FName("coat")) == 1);
		TestTrue(TEXT("The Warden who took it is walked off the lane"), Town->GetMark(FName("lanewarden.sold")) == 1 && Town->IsPersonLed(Find(TEXT("Lane Warden"))));

		GutTests::Screenshot(TEXT("58_rook_is_told_who"));
	} });

	// the other ways it can be counted to him
	struct FEnd
	{
		const TCHAR* Name;
		const TCHAR* Stood;
		int32 Throw;
		const TCHAR* Told;
		const TCHAR* Says;
		int32 Held;
		int32 Wardens;
		const TCHAR* Then;
	};

	static const FEnd Ends[] =
	{
		{ TEXT("all three paid"), TEXT("w2.nine=2"), 3, TEXT("All three paid"), TEXT("a coat off the peg"), 45, 20, TEXT("coat") },
		{ TEXT("Tarp Nine short"), TEXT(""), 3, TEXT("Twenty-four"), TEXT("a new keeper"), 30, 15, TEXT("fen.gone") },
		{ TEXT("skimmed, and found out"), TEXT("w2.nine=1"), 1, TEXT("all short"), TEXT("a runner up the Row"), 0, -5, TEXT("w2.kept") },
		{ TEXT("skimmed, and not found out"), TEXT("w2.nine=1"), 2, TEXT("all short"), TEXT("Short weeks happen"), 60, 20, TEXT("w2.kept") },
	};

	for (const FEnd& End : Ends)
	{
		Steps.Add({ 0.6f, [this, End]()
		{
			ATownGameMode* Town = GetTown();
			UGutGameInstance* Run = GetRun();

			if (Town->IsTalking())
			{
				Town->Interact();
			}

			Run->Story = FTownStoryState();
			Run->Ladder.Water = 0.0f;

			Town->Apply(FString(TEXT("w1=100 st.wardens=10 w2=2 w2.sump=1 w2.det=1 w2.fen=1 ")) + End.Stood);
			Town->Thrown = End.Throw;

			Town->Tick(0.0f);
			Town->Interact();

			TestTrue(*FString::Printf(TEXT("%s: he asks for the count"), End.Name), Town->GetWords().Contains(TEXT("Count")));
			TestTrue(*FString::Printf(TEXT("%s: it can be told him so"), End.Name), Say(End.Told));

			FString Last;

			for (int32 i = 0; i < 6 && Town->IsTalking(); ++i)
			{
				Last = Town->GetWords();
				Town->Interact();
			}

			TestFalse(*FString::Printf(TEXT("%s: the talk comes to an end"), End.Name), Town->IsTalking());
			TestTrue(*FString::Printf(TEXT("%s: the last thing he says is the right one (%s)"), End.Name, *Last), Last.Contains(End.Says));
			TestEqual(*FString::Printf(TEXT("%s: what the player holds"), End.Name), Town->GetMark(FName("water")), End.Held);
			TestEqual(*FString::Printf(TEXT("%s: where the Wardens stand"), End.Name), Town->GetMark(FName("st.wardens")), End.Wardens);
			TestTrue(*FString::Printf(TEXT("%s: the work is done, and %s is so"), End.Name, End.Then), Town->GetMark(FName("w2")) == 100 && Town->GetMark(FName(End.Then)) == 1);

			Town->Thrown.Reset();
		} });
	}

	// found out, he has no more work for whoever counted his water short to his face
	Steps.Add({ 0.5f, [this, GoTo]()
	{
		ATownGameMode* Town = GetTown();

		Town->Apply(TEXT("st.wardens=-5"));
		Town->Tick(0.0f);
		Town->Interact();

		TestTrue(*FString::Printf(TEXT("Rook has nothing for somebody he caught (%s)"), *Town->GetWords()), Town->GetWords().Contains(TEXT("counted my water short")));

		Town->Interact();

		// and where Tarp Nine was short, it has changed hands
		Town->Apply(TEXT("fen.gone=1"));

		GoTo(TEXT("/Game/Town/Lvl_RotgutRow"), TEXT("from_pool_street"));
	} });

	Steps.Add({ 1.0f, [this, Kept]()
	{
		const ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		TestTrue(TEXT("Fen is gone from Tarp Nine, and somebody else has it"), !Town->GetPeople()[Find(TEXT("Fen"))] && Town->GetPeople()[Find(TEXT("A new keeper"))] != nullptr);

		GutTests::Screenshot(TEXT("59_rotgut_row"));

		Run->bLadderStarted = Kept->bLadder;
		Run->Ladder = Kept->Ladder;
		Run->LadderAtRungStart = Kept->RungStart;
		Run->Story = Kept->Story;
		Run->Bag = Kept->Bag;
	}, In(TEXT("Rotgut Row")) });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownRopeTest, "Ashmarket.Town.Rope", GutTests::Flags)

bool FTownRopeTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace StoryTests;

	if (!AutomationOpenMap(TEXT("/Game/Town/Lvl_VelvetTin"), true))
	{
		AddError(TEXT("Could not open the Velvet Tin's level"));
		return false;
	}

	TSharedRef<FKept> Kept = MakeShared<FKept>();

	const auto In = [](const TCHAR* Name)
	{
		return [Name]() { return IsStreetReady() && GetTown()->GetPlace() && GetTown()->GetPlace()->Name == Name; };
	};

	const auto GoTo = [](const TCHAR* Level, const TCHAR* Arrive)
	{
		UGutGameInstance* Run = GetRun();

		Run->TownArrive = FName(Arrive);
		Run->TownStood.Reset();

		UGameplayStatics::OpenLevel(GetTown(), FName(Level), true);
	};

	const auto StandWith = [](const TCHAR* Name, const FVector2D& Off)
	{
		const ATownGameMode* Town = GetTown();
		const int32 Who = Find(Name);

		if (Who != INDEX_NONE)
		{
			const FVector Theirs = Town->GetPlace()->People[Who].Place;

			StandOn(FVector2D(Theirs.X + Off.X, Theirs.Y + Off.Y), FVector(-Off.X, -Off.Y, 0.0f).Rotation().Yaw);
		}

		return Who;
	};

	TArray<FScript::FStep> Steps;

	// somebody who has done the Wardens' first two pieces of work, with 60 L
	Steps.Add({ 0.5f, [this, Kept, StandWith]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		Kept->bLadder = Run->bLadderStarted;
		Kept->Ladder = Run->Ladder;
		Kept->RungStart = Run->LadderAtRungStart;
		Kept->Story = Run->Story;
		Kept->Bag = Run->Bag;

		Run->bStreetForced = true;
		Run->Story = FTownStoryState();
		Run->bLadderStarted = true;
		Run->Ladder.Water = 60.0f;

		TestTrue(TEXT("Madam Corazon and Captain Voss are in the court"), Find(TEXT("Madam Corazon")) != INDEX_NONE && Find(TEXT("Captain Voss")) != INDEX_NONE
			&& Town->GetPeople()[Find(TEXT("Madam Corazon"))] && Town->GetPeople()[Find(TEXT("Captain Voss"))]);

		StandWith(TEXT("Captain Voss"), FVector2D(-150.0f, 90.0f));
	}, In(TEXT("The Velvet Tin")) });

	Steps.Add({ 1.0f, [this]()
	{
		ATownGameMode* Town = GetTown();

		Town->Tick(0.0f);

		TestEqual(TEXT("The Captain is in reach at the back table"), Town->GetPersonInReach(), Find(TEXT("Captain Voss")));

		Town->Interact();

		TestTrue(*FString::Printf(TEXT("To somebody the Wardens do not know, the Captain has nothing (%s)"), *Town->GetWords()), Town->GetWords().Contains(TEXT("nothing I am selling")));

		Town->Interact();

		// with the Row's cut brought in
		Town->Apply(TEXT("w1=100 w2=100 st.wardens=20"));
		Town->Interact();

		TestTrue(*FString::Printf(TEXT("With the first two done, the Captain has Brandt to be brought in (%s)"), *Town->GetWords()), Town->GetWords().Contains(TEXT("Ilya Brandt")));

		GutTests::Screenshot(TEXT("60_captain_voss_at_the_back_table"));
	} });

	Steps.Add({ 0.4f, [this, GoTo]()
	{
		ATownGameMode* Town = GetTown();

		TestTrue(TEXT("Why he did it can be asked, and is not answered"), Say(TEXT("What did he tap it for")) && Town->GetWords().Contains(TEXT("did not ask")));
		TestTrue(TEXT("The work is taken"), Say(TEXT("I will bring him")) && Town->GetMark(FName("w3")) == 2);

		Town->Interact();

		TestFalse(TEXT("And the talk ends"), Town->IsTalking());

		GoTo(TEXT("/Game/Town/Lvl_ScrappersYard"), TEXT("from_pool_street"));
	} });

	// the yard: nobody has heard the name, until the Guildmaster is paid
	Steps.Add({ 0.8f, [this, StandWith]()
	{
		const ATownGameMode* Town = GetTown();

		TestTrue(TEXT("The Guildmaster and the crew boss are in the yard"), Town->GetPeople()[Find(TEXT("Guildmaster Okafor-Reyes"))] && Town->GetPeople()[Find(TEXT("Pike"))]);
		TestTrue(TEXT("And Brandt is not to be seen"), !Town->GetPeople()[Find(TEXT("Ilya Brandt"))]);

		StandWith(TEXT("Guildmaster Okafor-Reyes"), FVector2D(-175.0f, 0.0f));
	}, In(TEXT("The Scrappers' Yard")) });

	Steps.Add({ 1.0f, [this]()
	{
		ATownGameMode* Town = GetTown();

		Town->Tick(0.0f);

		TestEqual(TEXT("The Guildmaster is in reach"), Town->GetPersonInReach(), Find(TEXT("Guildmaster Okafor-Reyes")));

		Town->Interact();

		TestTrue(*FString::Printf(TEXT("The Guildmaster names a price (%s)"), *Town->GetWords()), Town->GetWords().Contains(TEXT("Forty litres")));
		// (and "Something else.", which goes on to whatever other work he has)
		TestEqual(TEXT("There are four things to say to it"), Town->GetAnswers().FilterByPredicate([](const FString& Answer) { return Answer != TEXT("Something else."); }).Num(), 4);

		GutTests::Screenshot(TEXT("61_the_guildmaster_names_a_price"));
	} });

	Steps.Add({ 0.4f, [this, StandWith]()
	{
		ATownGameMode* Town = GetTown();

		TestTrue(TEXT("Why he did it is answered here"), Say(TEXT("Why did he do it")) && Town->GetWords().Contains(TEXT("fever")));
		TestTrue(TEXT("Forty is paid"), Say(TEXT("Forty, for the crew")) && Town->GetMark(FName("water")) == 20 && Town->GetMark(FName("w3.where")) == 1 && Town->GetMark(FName("w3.how")) == 1);
		TestEqual(TEXT("The Guild thinks a little the less of it"), Town->GetMark(FName("st.scrappers")), -5);
		TestTrue(TEXT("And where he is is said"), Town->GetWords().Contains(TEXT("behind the tarp")));

		Town->Interact();

		TestFalse(TEXT("The talk ends"), Town->IsTalking());
		TestTrue(TEXT("Brandt is there to be found now"), Town->GetPeople()[Find(TEXT("Ilya Brandt"))] != nullptr);

		StandWith(TEXT("Ilya Brandt"), FVector2D(-150.0f, 0.0f));
	} });

	Steps.Add({ 1.0f, [this]()
	{
		ATownGameMode* Town = GetTown();

		Town->Tick(0.0f);

		TestEqual(TEXT("Brandt is in reach behind the tarp"), Town->GetPersonInReach(), Find(TEXT("Ilya Brandt")));

		Town->Interact();

		TestTrue(*FString::Printf(TEXT("He says what he did (%s)"), *Town->GetWords()), Town->GetWords().Contains(TEXT("two litres out of forty thousand")));
		TestEqual(TEXT("There are three things to do with him"), Town->GetAnswers().Num(), 3);

		GutTests::Screenshot(TEXT("62_ilya_brandt_behind_the_tarp"));
	} });

	Steps.Add({ 0.4f, [this, GoTo]()
	{
		ATownGameMode* Town = GetTown();

		TestTrue(TEXT("He is walked to the gate"), Say(TEXT("Walk in front of me")) && Town->GetMark(FName("w3.have")) == 1);
		TestTrue(TEXT("And walks off out of the yard"), Town->IsPersonLed(Find(TEXT("Ilya Brandt"))));

		Town->Interact();

		TestFalse(TEXT("With no more to be said to him"), Town->IsTalking());

		GoTo(TEXT("/Game/Town/Lvl_MainStreet"), TEXT("from_square"));
	} });

	// the gate: he is handed over
	Steps.Add({ 0.8f, [this, StandWith]()
	{
		const ATownGameMode* Town = GetTown();

		TestTrue(TEXT("Brandt is at the tally desk, brought in"), Town->GetPeople()[Find(TEXT("Ilya Brandt"))] != nullptr);
		TestTrue(TEXT("And nobody is under the gantry"), !Town->GetPeople()[Find(TEXT("Maren Brandt"))]);

		StandWith(TEXT("Sergeant Rook"), FVector2D(-185.0f, 0.0f));
	}, In(TEXT("Main Street")) });

	Steps.Add({ 1.0f, [this]()
	{
		ATownGameMode* Town = GetTown();

		Town->Tick(0.0f);
		Town->Interact();

		TestTrue(*FString::Printf(TEXT("Rook takes him (%s)"), *Town->GetWords()), Town->GetWords().Contains(TEXT("Up the stair with him")));
		TestEqual(TEXT("Fifty is counted out"), Town->GetMark(FName("water")), 70);
		TestEqual(TEXT("The Wardens think the better of it"), Town->GetMark(FName("st.wardens")), 35);
		TestEqual(TEXT("And so does the Pump"), Town->GetMark(FName("st.pump")), 5);
		TestTrue(TEXT("He is to hang, and the work is done"), Town->GetMark(FName("brandt")) == 1 && Town->GetMark(FName("w3")) == 100);

		GutTests::Screenshot(TEXT("63_rook_takes_brandt"));
	} });

	Steps.Add({ 0.4f, [this]()
	{
		ATownGameMode* Town = GetTown();

		Town->Interact();

		TestFalse(TEXT("The talk ends"), Town->IsTalking());
		TestTrue(TEXT("Maren Brandt is under the gantry"), Town->GetPeople()[Find(TEXT("Maren Brandt"))] != nullptr);

		// and the gantry can be looked up at, now that there is somebody on it
		StandOn(OnMap(-0.8f, 14.1f), 180.0f);
	} });

	Steps.Add({ 1.0f, [this]()
	{
		ATownGameMode* Town = GetTown();

		Town->Tick(0.0f);

		// (she is nearer than the door is: stepped a little off her, the door is what is in reach)
		if (Town->GetPersonInReach() == INDEX_NONE)
		{
			TestTrue(*FString::Printf(TEXT("The gantry is offered to be looked up at (%s)"), *Town->GetPrompt()), Town->GetPrompt().Contains(TEXT("gantry")));

			Town->Interact();

			TestTrue(*FString::Printf(TEXT("And what is on it is said (%s)"), *Town->GetNotice()), Town->GetNotice().Contains(TEXT("TAPPED THE LINE")));
		}
		else
		{
			TestEqual(TEXT("Maren Brandt is who is in reach under the gantry"), Town->GetPersonInReach(), Find(TEXT("Maren Brandt")));

			Town->Interact();

			TestTrue(TEXT("She says who is up there"), Town->GetWords().Contains(TEXT("That is Ilya")));

			Town->Interact();
		}

		GutTests::Screenshot(TEXT("64_under_the_gantry"));
	} });

	// the other ways it can be told to Rook
	struct FEnd
	{
		const TCHAR* Name;
		const TCHAR* Stood;
		int32 Throw;
		const TCHAR* Told;
		const TCHAR* Says;
		int32 Held;
		int32 Wardens;
	};

	static const FEnd Ends[] =
	{
		{ TEXT("let go, said dead, believed"), TEXT("brandt=2"), 2, TEXT("Brandt is dead"), TEXT("Dead is dead"), 50, 35 },
		{ TEXT("let go, said dead, not believed"), TEXT("brandt=2"), 1, TEXT("Brandt is dead"), TEXT("he is not dead"), 0, 10 },
		{ TEXT("let go, and said so"), TEXT("brandt=2"), 3, TEXT("I let him go"), TEXT("fifty litres go with him"), 0, 10 },
		{ TEXT("sold at the Block"), TEXT("brandt=3"), 3, TEXT(""), TEXT("not Mother Ledger's to sell"), 0, 10 },
	};

	for (const FEnd& End : Ends)
	{
		Steps.Add({ 0.6f, [this, End, StandWith]()
		{
			ATownGameMode* Town = GetTown();
			UGutGameInstance* Run = GetRun();

			if (Town->IsTalking())
			{
				Town->HandleBack();
			}

			Run->Story = FTownStoryState();
			Run->Ladder.Water = 0.0f;

			Town->Apply(FString(TEXT("w1=100 w2=100 st.wardens=20 w3=2 w3.where=1 ")) + End.Stood);
			Town->Thrown = End.Throw;

			StandWith(TEXT("Sergeant Rook"), FVector2D(-185.0f, 0.0f));

			Town->Tick(0.0f);
			Town->Interact();

			if (FCString::Strlen(End.Told) > 0)
			{
				TestTrue(*FString::Printf(TEXT("%s: it can be told him so"), End.Name), Say(End.Told));
			}

			FString Last;

			for (int32 i = 0; i < 6 && Town->IsTalking(); ++i)
			{
				Last = Town->GetWords();
				Town->Interact();
			}

			TestFalse(*FString::Printf(TEXT("%s: the talk comes to an end"), End.Name), Town->IsTalking());
			TestTrue(*FString::Printf(TEXT("%s: the last thing he says is the right one (%s)"), End.Name, *Last), Last.Contains(End.Says));
			TestEqual(*FString::Printf(TEXT("%s: what the player holds"), End.Name), Town->GetMark(FName("water")), End.Held);
			TestEqual(*FString::Printf(TEXT("%s: where the Wardens stand"), End.Name), Town->GetMark(FName("st.wardens")), End.Wardens);
			TestEqual(*FString::Printf(TEXT("%s: the work is over"), End.Name), Town->GetMark(FName("w3")), 100);

			Town->Thrown.Reset();
		} });
	}

	// and the way in among the sleepers, which is there only while he is being looked for
	Steps.Add({ 0.5f, [GoTo]()
	{
		GetRun()->Story = FTownStoryState();

		GoTo(TEXT("/Game/Town/Lvl_ScrappersYard"), TEXT("from_pool_street"));
	} });

	Steps.Add({ 0.8f, []()
	{
		StandOn(OnMap(135.7f, 206.2f), 0.0f);
	}, In(TEXT("The Scrappers' Yard")) });

	Steps.Add({ 1.0f, [this]()
	{
		ATownGameMode* Town = GetTown();

		Town->Tick(0.0f);

		TestFalse(*FString::Printf(TEXT("With nobody being looked for, there is no going in under the tarp (%s)"), *Town->GetPrompt()), Town->GetPrompt().Contains(TEXT("under the tarp")));

		Town->Apply(TEXT("w3=2"));
		Town->Thrown = 1;
		Town->Tick(0.0f);

		TestTrue(*FString::Printf(TEXT("While he is being looked for, there is (%s)"), *Town->GetPrompt()), Town->GetPrompt().Contains(TEXT("under the tarp")));

		Town->Interact();

		TestTrue(*FString::Printf(TEXT("What is found is said (%s)"), *Town->GetNotice()), Town->GetNotice().Contains(TEXT("Eight people asleep")));
		TestTrue(TEXT("He is found, and somebody woke"), Town->GetMark(FName("w3.where")) == 1 && Town->GetMark(FName("w3.how")) == 4 && Town->GetMark(FName("st.scrappers")) == -15);
		TestTrue(TEXT("And he is there to be spoken to"), Town->GetPeople()[Find(TEXT("Ilya Brandt"))] != nullptr);

		Town->Thrown.Reset();
	} });

	Steps.Add({ 0.3f, [Kept]()
	{
		UGutGameInstance* Run = GetRun();

		Run->bLadderStarted = Kept->bLadder;
		Run->Ladder = Kept->Ladder;
		Run->LadderAtRungStart = Kept->RungStart;
		Run->Story = Kept->Story;
		Run->Bag = Kept->Bag;
	} });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

/**
 *  Ashmarket.Town.ArmorForOwned   armor is bought for a fighter the player owns (25 November: "so I personally have to up my
 *                                 rank via me fighting?? what if I want to buy armor for my slaves?"). Somebody who owns
 *                                 a fighter and fights nowhere themselves buys a vest at Needle's counter: it is in the
 *                                 bag; given from the bag it is on the fighter who walks with them; a second piece for
 *                                 the same part takes its place and the first comes back; and the cage knows the piece
 *                                 by its name, to put it on whoever has it.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownArmorForOwnedTest, "Ashmarket.Town.ArmorForOwned", GutTests::Flags)

bool FTownArmorForOwnedTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace StoryTests;

	if (!AutomationOpenMap(TEXT("/Game/Town/Lvl_MainStreet"), true))
	{
		AddError(TEXT("Could not open Main Street's level"));
		return false;
	}

	struct FWas
	{
		bool bLadder = false;
		FGutStableState Stable;
		TArray<FGutBagItem> Bag;
	};

	TSharedRef<FWas> Was = MakeShared<FWas>();

	// the bag's line for armor, and giving it: the bag opened, the line gone to, and asked for
	const auto Give = [this]()
	{
		ATownGameMode* Town = GetTown();

		if (!Town->IsBagOpen())
		{
			Town->ToggleBag();
		}

		const TArray<FTownBagLine> Lines = Town->GetBagLines();
		const int32 Armor = Lines.IndexOfByPredicate([](const FTownBagLine& Line) { return Line.Part == TEXT("ARMOR"); });

		if (!TestTrue(TEXT("The bag has armor in it, under its own heading"), Lines.IsValidIndex(Armor)))
		{
			return;
		}

		TestTrue(*FString::Printf(TEXT("And it can be given (%s)"), *Lines[Armor].Why), Lines[Armor].bCanUse && Lines[Armor].Verb == TEXT("give it"));

		for (int32 i = 0; i < 40 && Town->GetBagChoice() != Armor; ++i)
		{
			Town->HandleMenuInput(EGutMenuInput::Down);
		}

		Town->HandleMenuInput(EGutMenuInput::Confirm);
		Town->ToggleBag();
	};

	TArray<FScript::FStep> Steps;

	Steps.Add({ 0.6f, [this, Was, Give]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		Was->bLadder = Run->bLadderStarted;
		Was->Stable = Run->Stable;
		Was->Bag = Run->Bag;

		// somebody who owns one fighter, who is walking with them, and has never fought
		Run->bLadderStarted = false;
		Run->Bag.Reset();
		Run->Stable = FGutStableState();
		Run->Stable.bStarted = true;
		Run->Stable.Water = 60.0f;

		FGutStableFighter Mine;

		Mine.FighterName = FText::FromString(TEXT("Tally"));
		Mine.bOwned = true;
		Mine.bInTow = true;

		Run->Stable.Fighters.Add(Mine);

		const int32 Needle = Find(TEXT("Needle"));

		if (!TestTrue(TEXT("Needle is on Main Street"), Needle != INDEX_NONE))
		{
			return;
		}

		Town->OpenShop(Needle);

		TArray<FTownShopLine> Lines = Town->GetShopLines();

		if (!TestTrue(TEXT("There is armor on the counter"), Lines.Num() >= 4))
		{
			return;
		}

		TestTrue(*FString::Printf(TEXT("An owner who does not fight is told where it goes, and is not turned away (%s)"), *Town->GetBagSaid()), Town->GetBagSaid().Contains(TEXT("goes in your bag")));
		TestTrue(*FString::Printf(TEXT("And can buy the first piece with 60 L (%s)"), *Lines[0].Why), Lines[0].bCanBuy);

		const float Held = Town->GetShopWater();

		TestEqual(TEXT("What the counter counts as held is what the owner holds"), Held, 60.0f);
		TestTrue(TEXT("It is bought"), Town->BuyAtShop(0));
		TestEqual(TEXT("And paid for"), Town->GetShopWater(), Held - Lines[0].Price);
		TestTrue(TEXT("And is in the bag"), Run->Bag.Num() == 1 && Run->Bag[0].Count == 1);

		const FName First = Run->Bag.IsEmpty() ? NAME_None : Run->Bag[0].Good;

		Town->CloseShop();

		Give();

		TestTrue(TEXT("Given, it is on the fighter who walks with the owner"), Run->Stable.Fighters[0].Armor.Contains(First));
		TestEqual(TEXT("And out of the bag"), Run->GetBagCount(First), 0);

		// another piece for the same part of the body: it takes the first one's place
		Town->OpenShop(Needle);

		Lines = Town->GetShopLines();

		int32 Same = INDEX_NONE;

		for (int32 i = 1; i < Lines.Num(); ++i)
		{
			if (Lines[i].Detail.Left(5) == Lines[0].Detail.Left(5) && Lines[i].bCanBuy)
			{
				Same = i;
				break;
			}
		}

		if (TestTrue(TEXT("There is a second piece for the same part that 40 L will buy"), Same != INDEX_NONE) && TestTrue(TEXT("Which is bought"), Town->BuyAtShop(Same)))
		{
			Town->CloseShop();

			Give();

			TestEqual(TEXT("The fighter has one piece on, the second"), Run->Stable.Fighters[0].Armor.Num(), 1);
			TestFalse(TEXT("Not the first"), Run->Stable.Fighters[0].Armor.Contains(First));
			TestEqual(TEXT("And the first is back in the bag"), Run->GetBagCount(First), 1);
		}

		Town->CloseShop();

		// what the cage lets in
		const AGutGameMode* Rules = GetDefault<AGutGameMode>(LoadClass<AGutGameMode>(nullptr, TEXT("/Game/Gut/Blueprints/BP_GutGameMode.BP_GutGameMode_C")));

		if (!TestNotNull(TEXT("The cage's rules are there to be asked"), Rules))
		{
			return;
		}

		TestTrue(TEXT("And the piece is found by its name, to be put on in the cage"), Rules->FindArmorPiece(First) != nullptr);
	}, []() { return IsStreetReady(); } });

	Steps.Add({ 0.3f, [Was]()
	{
		UGutGameInstance* Run = GetRun();

		Run->bLadderStarted = Was->bLadder;
		Run->Stable = Was->Stable;
		Run->Bag = Was->Bag;
	} });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

/**
 *  Ashmarket.Town.Rack   the yard is where things are kept (25 November: "the yard is for what? ... food I store there?").
 *                        At the rack in the yard, bread and tea go out of the bag onto it and come off it again, one at a
 *                        time, and the rack remembers what it holds.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownRackTest, "Ashmarket.Town.Rack", GutTests::Flags)

bool FTownRackTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace StoryTests;

	// an owner with one fighter standing in the yard, and bread and tea in the bag: before the yard is opened, which stands them
	struct FWas
	{
		bool bLadder = false;
		FGutStableState Stable;
		TArray<FGutBagItem> Bag;
		TArray<FGutBagItem> Rack;
	};

	TSharedRef<FWas> Was = MakeShared<FWas>();

	if (!AutomationOpenMap(TEXT("/Game/Town/Lvl_Yard"), true))
	{
		AddError(TEXT("Could not open the yard's level"));
		return false;
	}

	TArray<FScript::FStep> Steps;

	Steps.Add({ 0.6f, [this, Was]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		Was->bLadder = Run->bLadderStarted;
		Was->Stable = Run->Stable;
		Was->Bag = Run->Bag;
		Was->Rack = Run->Rack;

		Run->bLadderStarted = false;
		Run->Stable = FGutStableState();
		Run->Stable.bStarted = true;
		Run->Stable.Water = 20.0f;
		Run->Bag.Reset();
		Run->Rack.Reset();
		Run->AddToBag(FName("bread"), 2);
		Run->AddToBag(FName("tea"), 1);

		const UTownPlaceData* Place = Town->GetPlace();
		const int32 Door = Place ? Place->Doors.IndexOfByPredicate([](const FTownDoor& One) { return One.Deed == ETownDeed::Rack; }) : INDEX_NONE;

		if (!TestTrue(TEXT("The yard has a rack to go to"), Door != INDEX_NONE))
		{
			return;
		}

		StandOn(FVector2D(Place->Doors[Door].Place.X - 90.0f, Place->Doors[Door].Place.Y), 0.0f);
	}, []() { return IsStreetReady(); } });

	Steps.Add({ 1.0f, [this]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		Town->Tick(0.0f);

		TestTrue(*FString::Printf(TEXT("Standing at it, the rack is what is offered (%s)"), *Town->GetPrompt()), Town->GetPrompt().Contains(TEXT("rack")));

		Town->Interact();

		if (!TestTrue(TEXT("Its page opens"), Town->IsAtYardPage()))
		{
			return;
		}

		TArray<FTownShopLine> Lines = Town->GetShopLines();

		TestEqual(TEXT("With nothing on it, there are the two kinds of thing in the bag to put on it"), Lines.Num(), 2);
		TestTrue(*FString::Printf(TEXT("The first is the bread (%s)"), Lines.IsEmpty() ? TEXT("") : *Lines[0].Name), !Lines.IsEmpty() && Lines[0].Name.Contains(TEXT("Put on the rack")) && Lines[0].Name.Contains(TEXT("bread")));

		// one loaf onto the rack
		Town->HandleMenuInput(EGutMenuInput::Confirm);

		TestEqual(TEXT("One loaf is on the rack"), Run->GetRackCount(FName("bread")), 1);
		TestEqual(TEXT("And one is left in the bag"), Run->GetBagCount(FName("bread")), 1);

		Lines = Town->GetShopLines();

		TestTrue(*FString::Printf(TEXT("What is on the rack is listed first, to be taken off (%s)"), Lines.IsEmpty() ? TEXT("") : *Lines[0].Name),
			Lines.Num() == 3 && Lines[0].Name.Contains(TEXT("Take off the rack")) && Lines[0].Name.Contains(TEXT("bread")));

		// the tea too: the third line now
		Town->HandleMenuInput(EGutMenuInput::Down);
		Town->HandleMenuInput(EGutMenuInput::Down);
		Town->HandleMenuInput(EGutMenuInput::Confirm);

		TestEqual(TEXT("The tea is on the rack"), Run->GetRackCount(FName("tea")), 1);
		TestEqual(TEXT("And out of the bag"), Run->GetBagCount(FName("tea")), 0);

		// and they are there to be seen: a loaf and a kettle on its shelves ("I see nothing on the rack", 25 November)
		TestEqual(TEXT("What is on the rack stands on its shelves"), Town->GetRackThings().Num(), 2);

		for (const AActor* Thing : Town->GetRackThings())
		{
			const FVector At = Thing ? Thing->GetActorLocation() : FVector::ZeroVector;
			const float Up = At.Z - Town->GetPlace()->GetGroundZ(At.X);

			TestTrue(*FString::Printf(TEXT("%.0f cm off the ground, on a shelf, within the rack"), Up), Thing && Up > 30.0f && Up < 170.0f);
		}

		// and the loaf back off it: the first line
		Town->HandleMenuInput(EGutMenuInput::Up);
		Town->HandleMenuInput(EGutMenuInput::Up);
		Town->HandleMenuInput(EGutMenuInput::Confirm);

		TestEqual(TEXT("The loaf is off the rack"), Run->GetRackCount(FName("bread")), 0);
		TestEqual(TEXT("And both are in the bag again"), Run->GetBagCount(FName("bread")), 2);
		TestTrue(*FString::Printf(TEXT("What was done is said (%s)"), *Town->GetBagSaid()), Town->GetBagSaid().Contains(TEXT("off the rack")));

		GutTests::Screenshot(TEXT("72_the_rack"));
	} });

	Steps.Add({ 0.5f, [this, Was]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		Town->HandleBack();

		TestFalse(TEXT("Leaving shuts the page"), Town->IsAtYardPage());
		TestEqual(TEXT("With the loaf taken back, the kettle is what is left on the shelves"), Town->GetRackThings().Num(), 1);

		GutTests::Screenshot(TEXT("72b_on_the_rack"));

		Run->bLadderStarted = Was->bLadder;
		Run->Stable = Was->Stable;
		Run->Bag = Was->Bag;
		Run->Rack = Was->Rack;
	} });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

/**
 *  Ashmarket.Town.Tabs   the Last Call's first piece of work: taken from Captain Dolores on the Apron, the three tabs got
 *                        out of the three who owe them (one leaned on, one met half way, one threatened), counted onto
 *                        her table, and the board read afterwards; then the two other ways it can come out: paid out of
 *                        the player's own water, and the names sold to Mother Ledger.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownTabsTest, "Ashmarket.Town.Tabs", GutTests::Flags)

bool FTownTabsTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace StoryTests;

	if (!AutomationOpenMap(TEXT("/Game/Town/Lvl_LastCall"), true))
	{
		AddError(TEXT("Could not open the Last Call's level"));
		return false;
	}

	TSharedRef<FKept> Kept = MakeShared<FKept>();

	// stood by somebody, so far to their north and east (the level's X and Y), facing them
	const auto StandWith = [](const TCHAR* Name, const FVector2D& Off)
	{
		const ATownGameMode* Town = GetTown();
		const int32 Who = Find(Name);

		if (Who != INDEX_NONE)
		{
			const FVector Theirs = Town->GetPlace()->People[Who].Place;

			StandOn(FVector2D(Theirs.X + Off.X, Theirs.Y + Off.Y), FVector(-Off.X, -Off.Y, 0.0f).Rotation().Yaw);
		}

		return Who;
	};

	// talks to whoever is in reach, says the one thing, and hears them out
	const auto Ask = [this](const TCHAR* Of, const TCHAR* Hears, const TCHAR* Says)
	{
		ATownGameMode* Town = GetTown();

		Town->Tick(0.0f);

		TestEqual(*FString::Printf(TEXT("%s is in reach"), Of), Town->GetPersonInReach(), Find(Of));

		Town->Interact();

		TestTrue(*FString::Printf(TEXT("%s says the thing (%s)"), Of, *Town->GetWords()), Town->GetWords().Contains(Hears));

		if (FCString::Strlen(Says) > 0)
		{
			TestTrue(*FString::Printf(TEXT("%s can be told \"%s\""), Of, Says), Say(Says));
		}

		for (int32 i = 0; i < 4 && Town->IsTalking(); ++i)
		{
			Town->Interact();
		}

		if (Town->IsTalking())
		{
			Town->HandleBack();
		}
	};

	TArray<FScript::FStep> Steps;

	Steps.Add({ 0.5f, [this, Kept, StandWith]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		Kept->bLadder = Run->bLadderStarted;
		Kept->Ladder = Run->Ladder;
		Kept->RungStart = Run->LadderAtRungStart;
		Kept->Story = Run->Story;
		Kept->Bag = Run->Bag;

		Run->bStreetForced = true;
		Run->Story = FTownStoryState();
		Run->bLadderStarted = true;
		Run->Ladder.Water = 10.0f;

		for (const TCHAR* Name : { TEXT("Captain Dolores"), TEXT("A Warden corporal"), TEXT("A winch hand"), TEXT("A Chainmen collector") })
		{
			TestTrue(*FString::Printf(TEXT("%s is on the Apron"), Name), Find(Name) != INDEX_NONE && Town->GetPeople()[Find(Name)] != nullptr);
		}

		StandWith(TEXT("Captain Dolores"), FVector2D(0.0f, 205.0f));
	}, []() { return IsStreetReady() && GetTown()->GetPlace() && GetTown()->GetPlace()->Name == TEXT("The Last Call"); } });

	Steps.Add({ 1.0f, [this, Ask, StandWith]()
	{
		ATownGameMode* Town = GetTown();

		Ask(TEXT("Captain Dolores"), TEXT("I have a job for you"), TEXT("I will get it"));

		TestEqual(TEXT("The work is taken"), Town->GetMark(FName("d1")), 2);

		StandWith(TEXT("A Warden corporal"), FVector2D(0.0f, 150.0f));
	} });

	Steps.Add({ 0.8f, [this, Ask, StandWith]()
	{
		ATownGameMode* Town = GetTown();

		Ask(TEXT("A Warden corporal"), TEXT("whistle"), TEXT("Twelve litres. Now."));

		TestTrue(TEXT("Leaned on, the corporal pays twelve and is the more afraid"), Town->GetMark(FName("tab.w")) == 1 && Town->GetMark(FName("water")) == 22 && Town->GetMark(FName("fear")) == 1);

		StandWith(TEXT("A winch hand"), FVector2D(0.0f, 150.0f));
	} });

	Steps.Add({ 0.8f, [this, Ask, StandWith]()
	{
		ATownGameMode* Town = GetTown();

		Ask(TEXT("A winch hand"), TEXT("Nine"), TEXT("Give me five"));

		TestTrue(TEXT("Met half way, the winch hand gives five"), Town->GetMark(FName("tab.g")) == 1 && Town->GetMark(FName("water")) == 27);
		TestEqual(TEXT("And the Guild thinks the better of it"), Town->GetMark(FName("st.scrappers")), 2);

		StandWith(TEXT("A Chainmen collector"), FVector2D(0.0f, -150.0f));
	} });

	Steps.Add({ 0.8f, [this, Ask, StandWith]()
	{
		ATownGameMode* Town = GetTown();

		Ask(TEXT("A Chainmen collector"), TEXT("I am not collected from"), TEXT("Thirteen, or"));

		TestTrue(TEXT("The collector pays last"), Town->GetMark(FName("tab.c")) == 1 && Town->GetMark(FName("water")) == 40);
		TestEqual(TEXT("And the Chainmen remember it"), Town->GetMark(FName("st.chainmen")), -5);

		StandWith(TEXT("Captain Dolores"), FVector2D(0.0f, 205.0f));
	} });

	Steps.Add({ 0.8f, [this, Ask]()
	{
		ATownGameMode* Town = GetTown();

		Ask(TEXT("Captain Dolores"), TEXT("All three"), TEXT("Thirty-four, Captain"));

		TestEqual(TEXT("Thirty-four goes onto her table and eight comes back"), Town->GetMark(FName("water")), 14);
		TestEqual(TEXT("The work is done"), Town->GetMark(FName("d1")), 100);

		Ask(TEXT("Captain Dolores"), TEXT("Seat-belt sign is off"), TEXT(""));

		// the board, which stands by her: a little along from her table
		StandOn(OnMap(-37.5f, 262.0f), 270.0f);
	} });

	Steps.Add({ 0.8f, [this]()
	{
		ATownGameMode* Town = GetTown();

		Town->Tick(0.0f);

		// (the board is read as somebody is talked to, since 3 December: its answers are the cards)
		if (TestEqual(TEXT("The jobs board is what is in reach"), Town->GetPersonInReach(), Find(TEXT("The jobs board"))))
		{
			TestTrue(*FString::Printf(TEXT("The board is offered to be read (%s)"), *Town->GetPrompt()), Town->GetPrompt().Contains(TEXT("jobs board")));

			Town->Interact();

			TestTrue(*FString::Printf(TEXT("It says what it is (%s)"), *Town->GetWords()), Town->GetWords().Contains(TEXT("JOBS")));
			TestTrue(TEXT("With her work done the good cards can be asked for"), Say(TEXT("The bounty cards")));
			TestTrue(*FString::Printf(TEXT("And they are out (%s)"), *Town->GetWords()), Town->GetWords().Contains(TEXT("BOUNTY")));

			Town->HandleBack();

			Town->Apply(TEXT("bounty=20"));
			Town->Tick(0.0f);
			Town->Interact();

			TestTrue(TEXT("A bounty against the player is a new card on it"), Say(TEXT("A new card")));
			TestTrue(*FString::Printf(TEXT("And says what is offered (%s)"), *Town->GetWords()), Town->GetWords().Contains(TEXT("TWENTY LITRES")));

			if (Town->IsTalking())
			{
				Town->HandleBack();
			}
		}

		GutTests::Screenshot(TEXT("75_the_jobs_board"));
	} });

	// paid out of the player's own water
	Steps.Add({ 0.6f, [this, Ask, StandWith]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		Run->Story = FTownStoryState();
		Run->Ladder.Water = 40.0f;

		Town->Apply(TEXT("d1=2"));

		StandWith(TEXT("Captain Dolores"), FVector2D(0.0f, 205.0f));

		Ask(TEXT("Captain Dolores"), TEXT("not brought me my thirty-four"), TEXT("I will cover it myself"));

		TestTrue(TEXT("Covered, it costs thirty-four and pays eight, and she trusts the more"), Town->GetMark(FName("water")) == 14 && Town->GetMark(FName("trust")) == 43 && Town->GetMark(FName("d1")) == 100);

		// and the names sold to the book
		Run->Story = FTownStoryState();

		Town->Apply(TEXT("d1=2 d1.sold=1 tab.w=2 tab.g=2 tab.c=2"));

		Ask(TEXT("Captain Dolores"), TEXT("sold my regulars"), TEXT(""));

		TestTrue(TEXT("She knows, and it is over between them"), Town->GetMark(FName("d1")) == 100 && Town->GetMark(FName("dolores")) == -1);

		Ask(TEXT("Captain Dolores"), TEXT("Seat-belt sign is on for you"), TEXT(""));

		GutTests::Screenshot(TEXT("76_captain_dolores"));
	} });

	Steps.Add({ 0.4f, [Kept]()
	{
		UGutGameInstance* Run = GetRun();

		Run->bLadderStarted = Kept->bLadder;
		Run->Ladder = Kept->Ladder;
		Run->LadderAtRungStart = Kept->RungStart;
		Run->Story = Kept->Story;
		Run->Bag = Kept->Bag;
	} });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

/**
 *  Ashmarket.Town.NoteBook   Mother Ledger's note has her book on it (25 November: "THE NOTE is incomplete - I need to see
 *                            what I borrowed and what I owe and what I paid back - transaction by transaction on the
 *                            sheet"). Two loans and a payment at her table are three rows on the note in the bag, each
 *                            with what it did to the debt and what was owed after; more rows than a page holds are turned
 *                            through, and it opens on the last; a debt from before the book was kept is its first row.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownNoteBookTest, "Ashmarket.Town.NoteBook", GutTests::Flags)

bool FTownNoteBookTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace StoryTests;

	if (!AutomationOpenMap(TEXT("/Game/Town/Lvl_BlockSquare"), true))
	{
		AddError(TEXT("Could not open Block Square's level"));
		return false;
	}

	struct FWas
	{
		FGutWindowState Window;
		TArray<FGutDebtLine> Book;
	};

	TSharedRef<FWas> Was = MakeShared<FWas>();

	const auto Note = []()
	{
		const TArray<FTownBagLine> Lines = GetTown()->GetBagLines();

		return Lines.IndexOfByPredicate([](const FTownBagLine& Line) { return Line.Kind == ETownBagKind::Note; });
	};

	const auto StandByHer = []()
	{
		const int32 Lender = Find(TEXT("Mother Ledger"));

		if (Lender != INDEX_NONE)
		{
			const FVector Hers = GetTown()->GetPlace()->People[Lender].Place;

			StandOn(FVector2D(Hers.X, Hers.Y - 170.0f), 90.0f);
		}

		return Lender;
	};

	TArray<FScript::FStep> Steps;

	Steps.Add({ 0.5f, [this, Was, StandByHer]()
	{
		UGutGameInstance* Run = GetRun();

		Was->Window = Run->Window;
		Was->Book = Run->DebtBook;

		Run->Window = FGutWindowState();
		Run->Window.bStarted = true;
		Run->Window.Water = 10.0f;
		Run->DebtBook.Reset();

		TestTrue(TEXT("Mother Ledger is on the square"), StandByHer() != INDEX_NONE);
	}, []() { return IsStreetReady(); } });

	Steps.Add({ 1.0f, [this, Note]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		Town->Tick(0.0f);

		TestTrue(TEXT("With nothing owed there is no note in the bag"), Note() == INDEX_NONE);

		Town->Interact();

		// borrowed twice, and then all that is held paid back
		Town->HandleMenuInput(EGutMenuInput::Confirm);
		Town->HandleMenuInput(EGutMenuInput::Confirm);

		TestEqual(TEXT("Two loans are two lines in her book"), Run->DebtBook.Num(), 2);
		TestEqual(TEXT("And seventy is owed"), Run->Window.Debt, 70.0f);

		Town->HandleMenuInput(EGutMenuInput::Down);
		Town->HandleMenuInput(EGutMenuInput::Confirm);

		TestEqual(TEXT("Sixty paid leaves ten"), Run->Window.Debt, 10.0f);
		TestEqual(TEXT("And is a third line"), Run->DebtBook.Num(), 3);

		Town->HandleBack();

		const TArray<FTownBagLine> Lines = Town->GetBagLines();
		const int32 Paper = Note();

		if (!TestTrue(TEXT("The note is in the bag"), Lines.IsValidIndex(Paper)) || !TestEqual(TEXT("With a row for each"), Lines[Paper].Sheet.Num(), 3))
		{
			return;
		}

		const TArray<FTownSheetRow>& Rows = Lines[Paper].Sheet;

		TestEqual(TEXT("What is owed is said outright"), Lines[Paper].Count, FString(TEXT("you owe 10 L")));
		TestTrue(*FString::Printf(TEXT("The first row is a loan, with what was counted out (%s)"), *Rows[0].What), Rows[0].What.Contains(TEXT("lent")) && Rows[0].What.Contains(TEXT("25 L counted out")));
		TestTrue(*FString::Printf(TEXT("Written as thirty-five, and thirty-five owed after it (%s, %s)"), *Rows[0].Sum, *Rows[0].Owed), Rows[0].Sum == TEXT("+35") && Rows[0].Owed == TEXT("35"));
		TestTrue(TEXT("The second leaves seventy owed"), Rows[1].Sum == TEXT("+35") && Rows[1].Owed == TEXT("70"));
		TestTrue(*FString::Printf(TEXT("The third is the payment, and leaves ten (%s, %s, %s)"), *Rows[2].What, *Rows[2].Sum, *Rows[2].Owed),
			Rows[2].What.Contains(TEXT("paid")) && Rows[2].Sum == TEXT("-60") && Rows[2].Owed == TEXT("10"));

		// more than a page of it: a night of small sums kept at the window
		for (int32 i = 0; i < 14; ++i)
		{
			Run->Window.Debt += 2.0f;
			Run->WriteDebt(i % 3 == 0 ? TEXT("kept at the window, of 54 L won") : TEXT("lent at the window"), i % 3 == 0 ? -27.0f : 25.0f, i % 3 == 0 ? -27.0f : 35.0f, Run->Window.Debt);
		}

		Town->ToggleBag();

		for (int32 i = 0; i < 40 && Town->GetBagChoice() != Note(); ++i)
		{
			Town->HandleMenuInput(EGutMenuInput::Down);
		}

		TestEqual(TEXT("The bag is open on the note"), Town->GetBagChoice(), Note());
		TestEqual(TEXT("Seventeen rows are two pages"), ATownGameMode::GetSheetPages(17), 2);
		TestEqual(TEXT("It opens on the last, where what is owed now is"), Town->GetSheetPage(17), 1);

		Town->HandleMenuInput(EGutMenuInput::Right);

		TestEqual(TEXT("There is no page after the last"), Town->GetSheetPage(17), 1);

		GutTests::Screenshot(TEXT("70_the_note_last_page"));
	} });

	Steps.Add({ 0.5f, [this]()
	{
		ATownGameMode* Town = GetTown();

		Town->HandleMenuInput(EGutMenuInput::Left);

		TestEqual(TEXT("It is turned back to the first"), Town->GetSheetPage(17), 0);

		Town->HandleMenuInput(EGutMenuInput::Left);

		TestEqual(TEXT("And no further"), Town->GetSheetPage(17), 0);

		GutTests::Screenshot(TEXT("71_the_note_first_page"));
	} });

	// a debt from before the book was kept
	Steps.Add({ 0.5f, [this, Note, StandByHer]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		Town->ToggleBag();

		Run->DebtBook.Reset();
		Run->Window.Debt = 67.0f;
		Run->Window.Water = 7.0f;

		TArray<FTownBagLine> Lines = Town->GetBagLines();

		TestTrue(TEXT("An old debt with no book has the one row"), Lines.IsValidIndex(Note()) && Lines[Note()].Sheet.Num() == 1 && Lines[Note()].Sheet[0].Owed == TEXT("67"));

		StandByHer();

		Town->Tick(0.0f);
		Town->Interact();
		Town->HandleMenuInput(EGutMenuInput::Down);
		Town->HandleMenuInput(EGutMenuInput::Confirm);
		Town->HandleBack();

		Lines = Town->GetBagLines();

		TestEqual(TEXT("Seven paid off it leaves sixty"), Run->Window.Debt, 60.0f);
		TestTrue(TEXT("And the book begins with what was owed before, and then the payment"), Lines.IsValidIndex(Note()) && Lines[Note()].Sheet.Num() == 2
			&& Lines[Note()].Sheet[0].Owed == TEXT("67") && Lines[Note()].Sheet[1].Sum == TEXT("-7") && Lines[Note()].Sheet[1].Owed == TEXT("60"));
	} });

	Steps.Add({ 0.2f, [Was]()
	{
		UGutGameInstance* Run = GetRun();

		Run->Window = Was->Window;
		Run->DebtBook = Was->Book;
	} });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

namespace StoryTests
{
	/** Where a picture is taken from and what it looks at, in the map's own metres (x east, y north, z up) */
	struct FView
	{
		const TCHAR* Name;
		FVector From;
		FVector At;
		float FieldOfView;
	};

	/** Opens a place and saves fixed views of it as pictures: -GutLookOnly= keeps those whose name has it */
	static bool Look(FAutomationTestBase* Test, const TCHAR* Level, TConstArrayView<FView> Views)
	{
		using namespace TownTests;

		if (!AutomationOpenMap(Level, true))
		{
			Test->AddError(FString::Printf(TEXT("Could not open %s"), Level));
			return false;
		}

		FString Only;
		FParse::Value(FCommandLine::Get(), TEXT("GutLookOnly="), Only);

		TSharedRef<TWeakObjectPtr<ACameraActor>> Camera = MakeShared<TWeakObjectPtr<ACameraActor>>();

		TArray<FScript::FStep> Steps;

		Steps.Add({ 10.0f, [Camera]()
		{
			ATownGameMode* Town = GetTown();
			UWorld* World = Town->GetWorld();

			*Camera = World->SpawnActor<ACameraActor>();

			if (APlayerController* Eyes = World->GetFirstPlayerController())
			{
				Eyes->SetViewTarget(Camera->Get());

				if (AHUD* Words = Eyes->GetHUD())
				{
					Words->bShowHUD = false;
				}
			}
		}, []() { return IsStreetReady(); } });

		for (const FView& View : Views)
		{
			if (!Only.IsEmpty() && !FString(View.Name).Contains(Only))
			{
				continue;
			}

			Steps.Add({ 0.1f, [Camera, View]()
			{
				const auto InLevel = [](const FVector& OnTheMap) { return FVector((OnTheMap.Y - 208.0f) * 100.0f, (OnTheMap.X - 95.0f) * 100.0f, (OnTheMap.Z - 3.0f) * 100.0f); };

				if (ACameraActor* Seen = Camera->Get())
				{
					const FVector From = InLevel(View.From);

					Seen->SetActorLocationAndRotation(From, (InLevel(View.At) - From).Rotation());
					Seen->GetCameraComponent()->SetFieldOfView(View.FieldOfView);
					Seen->GetCameraComponent()->SetConstraintAspectRatio(false);
				}
			} });

			Steps.Add({ 1.2f, [View]() { GutTests::Screenshot(View.Name); } });
	}

		ADD_LATENT_AUTOMATION_COMMAND(FScript(Test, MoveTemp(Steps)));

		return true;
	}
}


/**
 *  Ashmarket.Town.TowThrough   two people led behind the player, one of them tied, are walked through Block Square on a
 *                              sale night: past the clerk's table, along the rope where the crowd stands thickest, to
 *                              the lender, and out to the mouth of Tin Lane. Neither is left behind, and neither stands
 *                              walking at somebody's back. ("My followers get stuck walking into people or walls a
 *                              lot", 30 November.)
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownTowThroughTest, "Ashmarket.Town.TowThrough", GutTests::Flags)

bool FTownTowThroughTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace StoryTests;

	// (the people of a crowd are only stood where something is drawn, and it is them this is walked through)
	if (!FApp::CanEverRender())
	{
		AddInfo(TEXT("Nobody of the crowd is stood in this run: run with --render"));
		return true;
	}

	struct FNotes
	{
		FGutStableState StableWas;
		bool bLadderWas = false;
		TOptional<bool> bForcedWas;

		TArray<FVector2D> Way;
		int32 Next = 0;
		float Walked = 0.0f;
		float Stood = 0.0f;

		/** For each of the two: the furthest they were from the player, and the longest they stood still while well behind */
		float Furthest[2] = { 0.0f, 0.0f };
		float Stuck[2] = { 0.0f, 0.0f };
		float LongestStuck[2] = { 0.0f, 0.0f };
		FVector Last[2] = { FVector::ZeroVector, FVector::ZeroVector };
	};

	TSharedRef<FNotes> Notes = MakeShared<FNotes>();

	// the owner and whoever is in tow are made before the place is: it stands them as it opens
	{
		UGutGameInstance* Run = nullptr;

		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (UGutGameInstance* One = Cast<UGutGameInstance>(Context.OwningGameInstance))
			{
				Run = One;
			}
		}

		if (!Run)
		{
			AddError(TEXT("There is no run to put an owner in"));
			return false;
		}

		Notes->StableWas = Run->Stable;
		Notes->bLadderWas = Run->bLadderStarted;
		Notes->bForcedWas = Run->bStreetForced;

		Run->bLadderStarted = false;
		Run->bStreetForced = true;
		Run->Stable = FGutStableState();
		Run->Stable.bStarted = true;
		Run->Stable.Water = 30.0f;

		for (int32 i = 0; i < 2; ++i)
		{
			const TCHAR* Body = i == 0 ? TEXT("Isaiah") : TEXT("Sunita");

			FGutStableFighter Mine;

			Mine.FighterName = FText::FromString(i == 0 ? TEXT("Crow") : TEXT("Wren"));
			Mine.Body = TSoftClassPtr<AActor>(FSoftObjectPath(FString::Printf(TEXT("/Game/Gut/Art/MetaHumans/%s/BP_%s.BP_%s_C"), Body, Body, Body)));
			Mine.bOwned = i == 1;
			Mine.bInTow = true;

			Run->Stable.Fighters.Add(Mine);
		}
	}

	if (!AutomationOpenMap(TEXT("/Game/Town/Lvl_BlockSquare"), true))
	{
		AddError(TEXT("Could not open Block Square's level"));
		return false;
	}

	TArray<FScript::FStep> Steps;

	Steps.Add({ 3.6f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();
		const UTownPlaceData* Place = Town->GetPlace();

		TestTrue(TEXT("Two are led behind the player, the second of them tied"), Town->GetTowBody(0) && Town->GetTowBody(1) && !Town->GetTowBody(0)->IsBound() && Town->GetTowBody(1)->IsBound());

		// In at the lane, through the bidders to the clerk's table, up the rope to the lender, back down through the thick
		// of them, and to the lane again: the square's fifty-six stand between x 8 and 26, y 135 and 164
		// (the rope before the Block runs north and south at x 19, with its gap at y 149.4 to 151.9)
		Notes->Way = { OnMap(17.5f, 150.6f), OnMap(20.5f, 150.6f), OnMap(25.4f, 143.6f), OnMap(20.5f, 150.6f), OnMap(17.5f, 150.6f),
			OnMap(9.5f, 140.0f), OnMap(12.0f, 158.0f), OnMap(5.2f, 164.0f) };
	}, []() { return IsStreetReady(); } });

	// walked, the way a player walks it: toward each place in turn, pushing through whoever is there. A step of the
	// script to each place: a step may not take more than a minute of the clock on the wall.
	for (int32 Leg = 0; Leg < 10; ++Leg)
	{
		Steps.Add({ 0.0f, [Notes]() { Notes->Walked = 0.0f; }, [Notes, Leg]()
		{
			ATownGameMode* Town = GetTown();
			AGutFighter* Walker = Town->GetWalker();
			const float Delta = Town->GetWorld()->GetDeltaSeconds();

			if (!Walker || !Notes->Way.IsValidIndex(Leg) || Notes->Next != Leg)
			{
				return true;
			}

			const FVector2D Here(Walker->GetActorLocation());
			const FVector2D To = Notes->Way[Leg];

			if (FVector2D::Distance(Here, To) < 70.0f)
			{
				++Notes->Next;
				return true;
			}

			Walker->AddMovementInput(FVector(To - Here, 0.0f).GetSafeNormal(), 1.0f);

			for (int32 i = 0; i < 2; ++i)
			{
				if (const AGutFighter* Led = Town->GetTowBody(i))
				{
					const float Apart = FVector::Dist2D(Led->GetActorLocation(), Walker->GetActorLocation());
					const bool bStill = FVector::Dist2D(Led->GetActorLocation(), Notes->Last[i]) < 40.0f * Delta;

					Notes->Furthest[i] = FMath::Max(Notes->Furthest[i], Apart);
					Notes->Stuck[i] = (bStill && Apart > 380.0f) ? Notes->Stuck[i] + Delta : 0.0f;
					Notes->LongestStuck[i] = FMath::Max(Notes->LongestStuck[i], Notes->Stuck[i]);
					Notes->Last[i] = Led->GetActorLocation();
				}
			}

			// (forty seconds of the game's time is more than any one stretch of it takes)
			return (Notes->Walked += Delta) > 40.0f;
		} });
	}

	Steps.Add({ 0.0f, [this, Notes]()
	{
		for (int32 i = 0; i < 2; ++i)
		{
			TestTrue(*FString::Printf(TEXT("%s was never left far behind (%.0f cm at the most)"), i == 0 ? TEXT("The one who walks free") : TEXT("The one who is tied"), Notes->Furthest[i]), Notes->Furthest[i] < 900.0f);
			TestTrue(*FString::Printf(TEXT("%s never stood held up for long while well behind (%.1f s at the most)"), i == 0 ? TEXT("The one who walks free") : TEXT("The one who is tied"), Notes->LongestStuck[i]), Notes->LongestStuck[i] < 3.2f);
		}
	} });

	// and when the player stands, they come up to their places behind
	Steps.Add({ 4.0f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();

		TestEqual(*FString::Printf(TEXT("The whole way was walked (the player is at %.0f %.0f)"), Town->GetWalker()->GetActorLocation().X, Town->GetWalker()->GetActorLocation().Y), Notes->Next, Notes->Way.Num());

		for (int32 i = 0; i < 2; ++i)
		{
			const AGutFighter* Led = Town->GetTowBody(i);
			const float Apart = Led ? FVector::Dist2D(Led->GetActorLocation(), Town->GetWalker()->GetActorLocation()) : -1.0f;

			TestTrue(*FString::Printf(TEXT("%s is behind the player when the player has stood a moment (%.0f cm)"), i == 0 ? TEXT("The one who walks free") : TEXT("The one who is tied"), Apart), Apart > 40.0f && Apart < 460.0f);

			// nobody of the place's people is stood in
			for (const AGutFighter* Other : Town->GetPeople())
			{
				if (Other && Led)
				{
					TestTrue(TEXT("and stands in nobody"), FVector::Dist2D(Other->GetActorLocation(), Led->GetActorLocation()) > 45.0f);
				}
			}
		}

		GetRun()->Stable = Notes->StableWas;
		GetRun()->bLadderStarted = Notes->bLadderWas;
		GetRun()->bStreetForced = Notes->bForcedWas;
	} });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

/**
 *  Ashmarket.Probe.Tow   Not a test: a look. Somebody the player owns walks behind them into a place, and is photographed
 *                        from in front, from close and from further off, over the first seconds: to catch what a
 *                        follower's body does that a fighter's in the cage does not (25 November: bright green forearms
 *                        and legs on a follower beside Rook). -GutProbeBody=Isaiah is whose body; -GutProbePlace=MainStreet
 *                        the place; -GutProbeHurt gives it the hurts of a fight; -GutProbeArmor has it wear the first
 *                        piece on the counter. Rendered runs only.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownProbeTowTest, "Ashmarket.Probe.Tow", GutTests::Flags)

bool FTownProbeTowTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;

	if (!FApp::CanEverRender())
	{
		return true;
	}

	FString Body = TEXT("Isaiah");
	FString Place = TEXT("MainStreet");

	FParse::Value(FCommandLine::Get(), TEXT("GutProbeBody="), Body);
	FParse::Value(FCommandLine::Get(), TEXT("GutProbePlace="), Place);

	const bool bHurt = FParse::Param(FCommandLine::Get(), TEXT("GutProbeHurt"));

	// the owner and whoever is in tow are made before the place is: it stands them as it opens
	{
		UGutGameInstance* Run = Cast<UGutGameInstance>(GEngine->GetWorldContexts().IsEmpty() ? nullptr : GEngine->GetWorldContexts()[0].OwningGameInstance.Get());

		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (UGutGameInstance* One = Cast<UGutGameInstance>(Context.OwningGameInstance))
			{
				Run = One;
			}
		}

		if (!Run)
		{
			AddError(TEXT("There is no run to put an owner in"));
			return false;
		}

		Run->bLadderStarted = false;
		Run->Stable = FGutStableState();
		Run->Stable.bStarted = true;
		Run->Stable.Water = 30.0f;

		FGutStableFighter Mine;

		Mine.FighterName = FText::FromString(TEXT("Crow"));
		Mine.Body = TSoftClassPtr<AActor>(FSoftObjectPath(FString::Printf(TEXT("/Game/Gut/Art/MetaHumans/%s/BP_%s.BP_%s_C"), *Body, *Body, *Body)));
		Mine.bOwned = false;
		Mine.bInTow = true;

		if (bHurt)
		{
			Mine.LimbHealth[0] = 12.0f;
			Mine.LimbHealth[2] = 9.0f;
			Mine.LimbHealth[3] = 15.0f;
		}

		// -GutProbeArmor=DA_Gut_Armor_RubberVest,DA_Gut_Armor_RubberGreaves has it wear those pieces
		FString Pieces;

		if (FParse::Value(FCommandLine::Get(), TEXT("GutProbeArmor="), Pieces, false))
		{
			TArray<FString> Names;
			Pieces.ParseIntoArray(Names, TEXT(","));

			for (const FString& Name : Names)
			{
				Mine.Armor.Add(FName(*Name));
			}
		}

		Run->Stable.Fighters.Add(Mine);
	}

	if (!AutomationOpenMap(FString::Printf(TEXT("/Game/Town/Lvl_%s"), *Place), true))
	{
		AddError(TEXT("Could not open the place"));
		return false;
	}

	TSharedRef<TWeakObjectPtr<ACameraActor>> Camera = MakeShared<TWeakObjectPtr<ACameraActor>>();

	TArray<FScript::FStep> Steps;

	Steps.Add({ 0.2f, [Camera]()
	{
		ATownGameMode* Town = GetTown();
		UWorld* World = Town->GetWorld();

		*Camera = World->SpawnActor<ACameraActor>();

		if (APlayerController* Eyes = World->GetFirstPlayerController())
		{
			Eyes->SetViewTarget(Camera->Get());

			if (AHUD* Words = Eyes->GetHUD())
			{
				Words->bShowHUD = false;
			}
		}
	}, []() { return IsStreetReady(); } });

	struct FShot
	{
		float After;
		float Off;
		float Side;
		const TCHAR* Name;
	};

	static const FShot Shots[] =
	{
		{ 0.3f, 260.0f, 60.0f, TEXT("tow_1_at_once_close") },
		{ 1.2f, 600.0f, 200.0f, TEXT("tow_2_soon_far") },
		{ 2.5f, 260.0f, -80.0f, TEXT("tow_3_after_3s_close") },
		{ 4.0f, 900.0f, 0.0f, TEXT("tow_4_after_7s_far") },
		{ 6.0f, 240.0f, 240.0f, TEXT("tow_5_after_13s_side") },
	};

	for (const FShot& Shot : Shots)
	{
		Steps.Add({ Shot.After, [this, Camera, Shot]()
		{
			const ATownGameMode* Town = GetTown();
			const AGutFighter* Towed = Town->GetTowBody(0);

			if (!TestNotNull(TEXT("Somebody is in tow"), Towed) || !Camera->IsValid())
			{
				return;
			}

			const FVector Middle = Towed->GetActorLocation() + FVector(0.0f, 0.0f, 10.0f);
			const FVector From = Middle + (Towed->GetActorForwardVector() * Shot.Off) + (Towed->GetActorRightVector() * Shot.Side) + FVector(0.0f, 0.0f, 40.0f);

			Camera->Get()->SetActorLocationAndRotation(From, (Middle - From).Rotation());
			Camera->Get()->GetCameraComponent()->SetFieldOfView(Shot.Off > 500.0f ? 30.0f : 50.0f);
			Camera->Get()->GetCameraComponent()->SetConstraintAspectRatio(false);
		} });

		Steps.Add({ 0.5f, [Shot]() { GutTests::Screenshot(Shot.Name); } });
	}

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

/**
 *  Ashmarket.Look.RotgutRow, .VelvetTin, .ScrappersYard   fixed views of a place saved as pictures. Not part of a test run.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownLookRotgutRowTest, "Ashmarket.Look.RotgutRow", GutTests::Flags)

bool FTownLookRotgutRowTest::RunTest(const FString& Parameters)
{
	using StoryTests::FView;

	static const FView Views[] =
	{
		{ TEXT("row_01_coming_down_the_cut"), FVector(-38.6f, 294.0f, 10.7f), FVector(-46.0f, 300.0f, 10.6f), 70.0f },
		{ TEXT("row_02_up_the_furrow"), FVector(-45.0f, 293.6f, 10.7f), FVector(-45.0f, 330.0f, 11.0f), 68.0f },
		{ TEXT("row_03_the_sump"), FVector(-44.2f, 298.4f, 10.7f), FVector(-49.6f, 302.6f, 11.4f), 66.0f },
		{ TEXT("row_04_under_the_wing"), FVector(-45.6f, 312.0f, 10.7f), FVector(-44.6f, 300.0f, 13.0f), 72.0f },
		{ TEXT("row_05_tarp_nine"), FVector(-44.0f, 325.6f, 10.7f), FVector(-49.6f, 329.6f, 11.4f), 62.0f },
		{ TEXT("row_06_detention"), FVector(-45.4f, 326.0f, 10.7f), FVector(-45.0f, 339.0f, 11.0f), 64.0f },
		{ TEXT("row_07_back_down_to_the_tail"), FVector(-45.2f, 322.0f, 10.7f), FVector(-45.0f, 288.0f, 12.5f), 66.0f },
		{ TEXT("row_08_east_stalls"), FVector(-46.6f, 305.0f, 10.7f), FVector(-40.2f, 309.0f, 11.3f), 66.0f },
		{ TEXT("row_09_from_above"), FVector(-45.0f, 314.0f, 58.0f), FVector(-44.9f, 314.5f, 9.0f), 62.0f },
		{ TEXT("row_10_from_the_west_bank"), FVector(-62.0f, 300.0f, 15.0f), FVector(-45.0f, 312.0f, 11.0f), 62.0f },
		{ TEXT("row_11_the_tail_from_the_furrow"), FVector(-44.4f, 297.4f, 10.7f), FVector(-45.0f, 286.0f, 14.5f), 80.0f },
		{ TEXT("row_12_the_tail_from_the_east_bank"), FVector(-28.0f, 300.0f, 13.0f), FVector(-45.0f, 281.0f, 14.0f), 70.0f },
	};

	return StoryTests::Look(this, TEXT("/Game/Town/Lvl_RotgutRow"), Views);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownLookVelvetTinTest, "Ashmarket.Look.VelvetTin", GutTests::Flags)

bool FTownLookVelvetTinTest::RunTest(const FString& Parameters)
{
	using StoryTests::FView;

	static const FView Views[] =
	{
		{ TEXT("tin_01_in_at_the_curtain"), FVector(-86.0f, 189.6f, 7.7f), FVector(-97.0f, 206.0f, 7.6f), 72.0f },
		{ TEXT("tin_02_the_trailers"), FVector(-96.0f, 194.0f, 7.7f), FVector(-96.0f, 209.0f, 7.6f), 78.0f },
		{ TEXT("tin_03_madam_corazon"), FVector(-95.2f, 203.4f, 7.6f), FVector(-96.0f, 206.3f, 7.5f), 60.0f },
		{ TEXT("tin_04_the_back_table"), FVector(-108.6f, 202.2f, 7.6f), FVector(-112.0f, 205.0f, 7.3f), 62.0f },
		{ TEXT("tin_05_back_to_the_gate"), FVector(-104.0f, 205.0f, 7.7f), FVector(-86.0f, 188.0f, 7.4f), 66.0f },
		{ TEXT("tin_06_the_court_from_the_west"), FVector(-114.6f, 192.0f, 7.7f), FVector(-92.0f, 202.0f, 7.4f), 70.0f },
		{ TEXT("tin_07_from_above"), FVector(-98.0f, 199.0f, 46.0f), FVector(-97.9f, 200.0f, 6.0f), 62.0f },
		{ TEXT("tin_08_from_the_south_east"), FVector(-74.0f, 180.0f, 16.0f), FVector(-98.0f, 202.0f, 7.0f), 60.0f },
	};

	return StoryTests::Look(this, TEXT("/Game/Town/Lvl_VelvetTin"), Views);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownLookTinHouseTest, "Ashmarket.Look.TinHouse", GutTests::Flags)

bool FTownLookTinHouseTest::RunTest(const FString& Parameters)
{
	using StoryTests::FView;

	static const FView Views[] =
	{
		{ TEXT("tin_house_01_in_at_the_door"), FVector(-5.6f, -2.0f, 1.65f), FVector(0.0f, 0.4f, 1.2f), 78.0f },
		{ TEXT("tin_house_02_the_bar"), FVector(-3.6f, -1.6f, 1.6f), FVector(-5.2f, 1.6f, 1.2f), 70.0f },
		{ TEXT("tin_house_03_the_floor"), FVector(-6.4f, 0.2f, 1.7f), FVector(2.0f, -0.6f, 1.1f), 74.0f },
		{ TEXT("tin_house_04_the_desk"), FVector(-0.4f, -1.6f, 1.6f), FVector(-0.4f, 2.0f, 1.1f), 68.0f },
		{ TEXT("tin_house_05_the_seats"), FVector(-0.8f, 1.2f, 1.6f), FVector(-0.8f, -2.2f, 0.9f), 76.0f },
		{ TEXT("tin_house_06_to_the_curtain"), FVector(-0.5f, 0.0f, 1.6f), FVector(3.5f, 0.0f, 1.2f), 62.0f },
		{ TEXT("tin_house_07_the_room"), FVector(3.9f, -1.9f, 1.65f), FVector(6.0f, 1.2f, 0.8f), 80.0f },
		{ TEXT("tin_house_08_the_room_from_the_bed"), FVector(6.7f, 0.2f, 1.6f), FVector(4.2f, -1.6f, 0.9f), 80.0f },
		{ TEXT("tin_house_09_back_down_the_house"), FVector(3.1f, 0.3f, 1.65f), FVector(-5.0f, 0.2f, 1.1f), 74.0f },
		// each of the six, from where somebody speaking to them stands
		{ TEXT("tin_house_10_marigold"), FVector(-0.46f, 0.23f, 1.2f), FVector(1.3f, -1.25f, 0.95f), 70.0f },
		{ TEXT("tin_house_11_aster"), FVector(-1.11f, 0.96f, 1.2f), FVector(-1.9f, -1.2f, 0.95f), 70.0f },
		{ TEXT("tin_house_12_clover"), FVector(-5.36f, -1.69f, 1.2f), FVector(-3.2f, -0.9f, 0.95f), 70.0f },
		{ TEXT("tin_house_13_fennel"), FVector(0.42f, -0.12f, 1.2f), FVector(2.3f, 1.2f, 0.95f), 70.0f },
		{ TEXT("tin_house_14_rue"), FVector(2.1f, 0.25f, 1.2f), FVector(2.85f, -1.9f, 0.95f), 70.0f },
		{ TEXT("tin_house_15_yarrow"), FVector(-2.15f, -1.49f, 1.2f), FVector(-3.3f, 0.5f, 0.95f), 70.0f },
	};

	return StoryTests::Look(this, TEXT("/Game/Town/Lvl_TinHouse"), Views);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownLookLastCallTest, "Ashmarket.Look.LastCall", GutTests::Flags)

bool FTownLookLastCallTest::RunTest(const FString& Parameters)
{
	using StoryTests::FView;

	static const FView Views[] =
	{
		{ TEXT("call_01_in_round_the_tail"), FVector(-37.0f, 275.4f, 11.9f), FVector(-36.0f, 255.0f, 11.6f), 75.0f },
		{ TEXT("call_02_the_captains_table"), FVector(-35.4f, 260.0f, 11.8f), FVector(-39.5f, 258.6f, 11.6f), 62.0f },
		{ TEXT("call_03_the_wreck_from_the_apron"), FVector(-24.0f, 258.0f, 11.9f), FVector(-45.0f, 254.0f, 13.0f), 85.0f },
		{ TEXT("call_04_the_fire"), FVector(-28.6f, 266.6f, 11.8f), FVector(-33.6f, 261.6f, 11.2f), 70.0f },
		{ TEXT("call_05_south_tables"), FVector(-32.0f, 255.0f, 11.8f), FVector(-34.0f, 246.0f, 11.2f), 72.0f },
		{ TEXT("call_06_the_board"), FVector(-36.2f, 262.6f, 11.8f), FVector(-39.2f, 261.4f, 11.4f), 60.0f },
		{ TEXT("call_07_from_above"), FVector(-33.0f, 258.0f, 60.0f), FVector(-32.9f, 259.0f, 10.0f), 62.0f },
		{ TEXT("call_08_from_the_south_east"), FVector(-8.0f, 228.0f, 24.0f), FVector(-38.0f, 260.0f, 11.0f), 60.0f },
	};

	return StoryTests::Look(this, TEXT("/Game/Town/Lvl_LastCall"), Views);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownLookScrappersYardTest, "Ashmarket.Look.ScrappersYard", GutTests::Flags)

bool FTownLookScrappersYardTest::RunTest(const FString& Parameters)
{
	using StoryTests::FView;

	static const FView Views[] =
	{
		{ TEXT("yard_s_01_in_at_the_gate"), FVector(113.6f, 176.2f, 6.95f), FVector(127.0f, 198.0f, 7.0f), 72.0f },
		{ TEXT("yard_s_02_the_weigh_house"), FVector(124.0f, 190.6f, 6.95f), FVector(127.2f, 199.0f, 7.4f), 66.0f },
		{ TEXT("yard_s_03_the_guildmaster"), FVector(124.2f, 194.6f, 6.9f), FVector(125.6f, 197.3f, 6.8f), 60.0f },
		{ TEXT("yard_s_04_the_crew"), FVector(126.4f, 201.0f, 6.95f), FVector(133.4f, 208.0f, 6.6f), 68.0f },
		{ TEXT("yard_s_05_behind_the_tarp"), FVector(134.6f, 206.0f, 6.95f), FVector(136.3f, 210.4f, 6.6f), 70.0f },
		{ TEXT("yard_s_06_plate_bay"), FVector(120.0f, 201.6f, 6.95f), FVector(120.3f, 209.6f, 6.6f), 70.0f },
		{ TEXT("yard_s_07_back_to_the_gate"), FVector(133.0f, 203.0f, 6.95f), FVector(113.0f, 177.0f, 6.6f), 66.0f },
		{ TEXT("yard_s_08_from_above"), FVector(125.0f, 193.0f, 52.0f), FVector(125.1f, 194.0f, 5.0f), 62.0f },
		{ TEXT("yard_s_09_from_the_south_west"), FVector(106.0f, 166.0f, 17.0f), FVector(127.0f, 197.0f, 6.0f), 60.0f },
	};

	return StoryTests::Look(this, TEXT("/Game/Town/Lvl_ScrappersYard"), Views);
}

/**
 *  Somebody standing in a crowd, walked into, says something and steps aside, and the player can walk through where
 *  they stood; with the player gone they go back. ("Nothing happens when I bump into someone - unmoveable and
 *  non-reactionary", 26 November: the people of a crowd were a square of ground that could not be stood on.)
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownBumpCrowdTest, "Ashmarket.Town.BumpCrowd", GutTests::Flags)

bool FTownBumpCrowdTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace StoryTests;

	struct FNotes
	{
		TWeakObjectPtr<AGutCrowd> Crowd;
		int32 Who = INDEX_NONE;
		FVector Home = FVector::ZeroVector;
		FVector2D From = FVector2D::ZeroVector;
		FVector2D Toward = FVector2D::ZeroVector;
		float Walked = 0.0f;
	};

	TSharedRef<FNotes> Notes = MakeShared<FNotes>();

	// (a crowd's people are stood only where something is drawn: a run that draws nothing has nobody to walk into)
	if (!FApp::CanEverRender())
	{
		AddInfo(TEXT("Nothing is drawn in this run, so no crowd is stood: run with --render"));
		return true;
	}

	if (!AutomationOpenMap(TEXT("/Game/Town/Lvl_ScrappersYard"), true))
	{
		AddError(TEXT("Could not open the Scrappers' Yard's level"));
		return false;
	}

	TArray<FScript::FStep> Steps;

	Steps.Add({ 0.8f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();

		// somebody of a crowd who can be walked up to, with open ground behind them to walk on through to
		for (TActorIterator<AGutCrowd> It(Town->GetWorld()); It && Notes->Who == INDEX_NONE; ++It)
		{
			for (int32 i = 0; i < 64 && Notes->Who == INDEX_NONE; ++i)
			{
				const FVector Stood = It->GetStood(i);

				if (Stood.IsZero())
				{
					break;
				}

				const FVector2D At(Stood.X, Stood.Y);

				for (const FVector2D& Side : { FVector2D(1.0f, 0.0f), FVector2D(-1.0f, 0.0f), FVector2D(0.0f, 1.0f), FVector2D(0.0f, -1.0f) })
				{
					if (Town->IsOpenGround(At + (Side * 150.0f)) && Town->IsOpenGround(At + (Side * 110.0f)) && Town->IsOpenGround(At - (Side * 120.0f)))
					{
						Notes->Crowd = *It;
						Notes->Who = i;
						Notes->Home = Stood;
						Notes->From = At + (Side * 150.0f);
						Notes->Toward = Side * -1.0f;
						break;
					}
				}
			}
		}

		if (!TestTrue(TEXT("There is somebody of a crowd in the Scrappers' Yard who can be walked up to"), Notes->Who != INDEX_NONE))
		{
			return;
		}

		TestFalse(TEXT("The ground they stand on cannot be stood on"), Town->IsOpenGround(FVector2D(Notes->Home.X, Notes->Home.Y)));

		StandOn(Notes->From, FVector(Notes->Toward.X, Notes->Toward.Y, 0.0f).Rotation().Yaw);
	}, []()
	{
		// (a crowd is stood a moment after the place opens: not before every one of them has somebody in it)
		bool bStood = IsStreetReady();
		int32 Crowds = 0;

		for (TActorIterator<AGutCrowd> It(GetTown()->GetWorld()); It && bStood; ++It)
		{
			bStood = !It->GetStood(0).IsZero();
			++Crowds;
		}

		return bStood && Crowds > 0;
	} });

	Steps.Add({ 0.1f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();

		if (Notes->Who == INDEX_NONE)
		{
			return;
		}

		const FTownCall* Bark = Town->GetBark();

		if (TestNotNull(TEXT("Walked into, they say something"), Bark))
		{
			TestTrue(*FString::Printf(TEXT("As one of the crowd (%s: %s)"), *Bark->Speaker, *Bark->Words), Bark->Speaker.Contains(TEXT("in the crowd")) && !Bark->Words.IsEmpty());
			TestEqual(TEXT("A woman is called a woman and a man a man"), Bark->Speaker.Contains(TEXT("woman")), Notes->Crowd->IsWoman(Notes->Who));
		}

		TestTrue(*FString::Printf(TEXT("And they are stepping aside (after %.2f s of walking at them)"), Notes->Walked), Notes->Crowd->IsShoved(Notes->Who) && Town->GetShovedCount() == 1);
		TestFalse(TEXT("Their short step still covers part of their original footprint"), Town->IsOpenGround(FVector2D(Notes->Home.X, Notes->Home.Y)));

		GutTests::Screenshot(TEXT("75_crowd_walked_into"));
	}, [Notes]()
	{
		ATownGameMode* Town = GetTown();

		if (Notes->Who == INDEX_NONE)
		{
			return true;
		}

		Town->GetWalker()->AddMovementInput(FVector(Notes->Toward.X, Notes->Toward.Y, 0.0f), 1.0f);

		Notes->Walked += Town->GetWorld()->GetDeltaSeconds();

		return Town->GetBark() != nullptr || Notes->Walked >= 3.0f;
	} });

	// walks on through where they stood
	Steps.Add({ 0.1f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();

		if (Notes->Who == INDEX_NONE)
		{
			return;
		}

		const FVector Now = Notes->Crowd->GetStood(Notes->Who);
		const float Off = FVector::Dist2D(Now, Notes->Home);

		TestTrue(*FString::Printf(TEXT("They have stepped aside from where they stood (%.0f cm)"), Off), Off > 12.0f && Off <= 26.0f);

		const FVector2D Here(Town->GetWalker()->GetActorLocation());
		const float Past = FVector2D::DotProduct(Here - FVector2D(Notes->Home.X, Notes->Home.Y), Notes->Toward);

		TestTrue(*FString::Printf(TEXT("And the player has walked through where they stood (%.0f cm past it)"), Past), Past > 20.0f);

		GutTests::Screenshot(TEXT("76_crowd_stepped_aside"));

		// and the player goes off
		StandOn(Notes->From + FVector2D(0.0f, 0.0f), 0.0f);
		StandOn(FVector2D(Notes->Home.X, Notes->Home.Y) - (Notes->Toward * 150.0f), 0.0f);
	}, [Notes]()
	{
		ATownGameMode* Town = GetTown();

		if (Notes->Who == INDEX_NONE)
		{
			return true;
		}

		Town->GetWalker()->AddMovementInput(FVector(Notes->Toward.X, Notes->Toward.Y, 0.0f), 1.0f);

		Notes->Walked += Town->GetWorld()->GetDeltaSeconds();

		const FVector2D Here(Town->GetWalker()->GetActorLocation());

		return FVector2D::DotProduct(Here - FVector2D(Notes->Home.X, Notes->Home.Y), Notes->Toward) > 60.0f || Notes->Walked >= 8.0f;
	} });

	Steps.Add({ 0.1f, [this, Notes]()
	{
		if (Notes->Who != INDEX_NONE)
		{
			GetTown()->GetWalker()->SetActorLocation(GetTown()->GetWalker()->GetActorLocation() + FVector(Notes->Toward.X, Notes->Toward.Y, 0.0f) * -900.0f);
		}
	} });

	Steps.Add({ 1.5f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();

		if (Notes->Who != INDEX_NONE)
		{
			const float Off = FVector::Dist2D(Notes->Crowd->GetStood(Notes->Who), Notes->Home);

			TestTrue(*FString::Printf(TEXT("When the player has gone they are back where they stood (%.0f cm off it)"), Off), Off < 8.0f && Town->GetShovedCount() == 0);
			TestFalse(TEXT("And that ground cannot be stood on again"), Town->IsOpenGround(FVector2D(Notes->Home.X, Notes->Home.Y)));
		}
	}, [Notes]()
	{
		return Notes->Who == INDEX_NONE || GetTown()->GetShovedCount() == 0 || (Notes->Walked += GetTown()->GetWorld()->GetDeltaSeconds()) > 24.0f;
	} });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

/**
 *  Several games kept apart: one put away as it stands, another begun, the first taken up again as it was left, and one
 *  thrown away. ("Add a way to save - multiple games", 26 November.) Written to disk under names of the test's own,
 *  so that nobody's games are touched.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownGamesTest, "Ashmarket.Town.Games", GutTests::Flags)

bool FTownGamesTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace StoryTests;

	struct FNotes
	{
		FTownStoryState Story;
		FString Stem, Slot, Settings;
		bool bSaved = false;
		int32 Game = 0;
	};

	TSharedRef<FNotes> Notes = MakeShared<FNotes>();

	if (!AutomationOpenMap(TEXT("/Game/Town/Lvl_PoolStreet"), true))
	{
		AddError(TEXT("Could not open Pool Street's level"));
		return false;
	}

	TArray<FScript::FStep> Steps;

	Steps.Add({ 3.5f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		Notes->Story = Run->Story;
		Notes->Stem = Run->GameSlotStem;
		Notes->Slot = Run->SaveSlotName;
		Notes->Settings = Run->SettingsSlotName;
		Notes->bSaved = Run->bSaveEnabled;
		Notes->Game = Run->Game;

		Run->GameSlotStem = TEXT("TestGutRun");
		Run->SettingsSlotName = TEXT("TestGutSettings");
		Run->Game = 0;
		Run->SaveSlotName = Run->GetGameSlot(0);
		Run->bSaveEnabled = true;

		for (int32 i = 0; i < UGutGameInstance::GameCount; ++i)
		{
			UGameplayStatics::DeleteGameInSlot(Run->GetGameSlot(i), 0);

			// (and the last good one kept beside it, and anything put aside: nothing of this test's is left among the player's games)
			for (const TCHAR* Kept : { TEXT(".sav.bak"), TEXT(".sav.broken"), TEXT(".sav.new") })
			{
				IFileManager::Get().Delete(*(FPaths::ProjectSavedDir() / TEXT("SaveGames") / (Run->GetGameSlot(i) + Kept)), false, true, true);
			}
		}

		// something done in the first game
		Run->Story.Marks.Add(FName("test.games"), 7);

		TestTrue(TEXT("A game in which something has been done in the town is written down"), Run->SaveRun());
		TestFalse(TEXT("The game being played is described"), Run->DescribeGame(0).IsEmpty());
		TestTrue(TEXT("Nothing is kept in the second place"), Run->DescribeGame(1).IsEmpty());

		// the stopped menu has a line for them, which opens a page of them
		Town->SetStopped(true);

		TestEqual(TEXT("The stopped menu has its lines"), Town->GetStoppedLines().Num(), TownStoppedLines::Count);
		TestTrue(*FString::Printf(TEXT("One of them says which game this is (%s)"), *Town->GetStoppedLines()[TownStoppedLines::Games]), Town->GetStoppedLines()[TownStoppedLines::Games].Contains(TEXT("game 1 of 4")));

		for (int32 i = 0; i < TownStoppedLines::Games; ++i)
		{
			Town->HandleMenuInput(EGutMenuInput::Down);
		}

		Town->HandleMenuInput(EGutMenuInput::Confirm);

		TestEqual(TEXT("It opens the page of games"), Town->GetStoppedPage(), 1);
		TestEqual(TEXT("With a line for each and a way back"), Town->GetStoppedLines().Num(), UGutGameInstance::GameCount + 1);
		TestTrue(*FString::Printf(TEXT("The one being played is marked (%s)"), *Town->GetStoppedLines()[0]), Town->GetStoppedLines()[0].Contains(TEXT("the one you are playing")));
		TestTrue(*FString::Printf(TEXT("An empty one says so (%s)"), *Town->GetStoppedLines()[1]), Town->GetStoppedLines()[1].Contains(TEXT("begin a new game")));

		GutTests::Screenshot(TEXT("77_your_games"));
	}, []() { return IsStreetReady(); } });

	Steps.Add({ 0.3f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		// the second game, which is empty: what can be done with it
		Town->HandleMenuInput(EGutMenuInput::Down);
		Town->HandleMenuInput(EGutMenuInput::Confirm);

		TestEqual(TEXT("Choosing another game asks what to do with it"), Town->GetStoppedPage(), 2);
		TestEqual(TEXT("An empty one can be begun, or left"), Town->GetStoppedLines().Num(), 2);

		GutTests::Screenshot(TEXT("78_a_new_game"));

		// (the menu's own line opens the town from its beginning as well: here the game is taken up and the test stays where it is)
		Town->SetStopped(false);
		Town->SetStopped(false);
		Town->SetStopped(false);

		TestFalse(TEXT("Three times back is out of the menu"), Town->IsStopped());

		Run->PlayGame(1);

		TestEqual(TEXT("The second game is the one being played"), Run->Game, 1);
		TestTrue(TEXT("It is new: nothing done in the first is done in it"), Run->Story.Marks.IsEmpty() && !Run->Stable.bStarted && !Run->bLadderStarted);
		TestFalse(TEXT("And the first is kept, described as it was left"), Run->DescribeGame(0).IsEmpty());

		Run->Story.Marks.Add(FName("test.two"), 1);

		// back to the first
		Run->PlayGame(0);

		TestEqual(TEXT("The first game taken up again"), Run->Game, 0);
		TestEqual(TEXT("Is as it was left"), Run->Story.Marks.FindRef(FName("test.games")), 7);
		TestFalse(TEXT("With nothing of the second in it"), Run->Story.Marks.Contains(FName("test.two")));
		TestFalse(TEXT("The second is kept too"), Run->DescribeGame(1).IsEmpty());

		// the page of games, with the second now kept: it can be played or forgotten
		Town->SetStopped(true);

		for (int32 i = 0; i < TownStoppedLines::Games; ++i)
		{
			Town->HandleMenuInput(EGutMenuInput::Down);
		}

		Town->HandleMenuInput(EGutMenuInput::Confirm);
		Town->HandleMenuInput(EGutMenuInput::Down);
		Town->HandleMenuInput(EGutMenuInput::Confirm);

		TestEqual(TEXT("A kept one can be played, forgotten, or left"), Town->GetStoppedLines().Num(), 3);

		Town->HandleMenuInput(EGutMenuInput::Down);
		Town->HandleMenuInput(EGutMenuInput::Confirm);

		TestTrue(TEXT("Forgotten, it is gone"), Run->DescribeGame(1).IsEmpty());
		TestEqual(TEXT("And the page of games is up again"), Town->GetStoppedPage(), 1);
		TestEqual(TEXT("The game being played is untouched"), Run->Story.Marks.FindRef(FName("test.games")), 7);

		Town->SetStopped(false);
		Town->SetStopped(false);

		// and nothing of the test is left
		for (int32 i = 0; i < UGutGameInstance::GameCount; ++i)
		{
			UGameplayStatics::DeleteGameInSlot(Run->GetGameSlot(i), 0);

			// (and the last good one kept beside it, and anything put aside: nothing of this test's is left among the player's games)
			for (const TCHAR* Kept : { TEXT(".sav.bak"), TEXT(".sav.broken"), TEXT(".sav.new") })
			{
				IFileManager::Get().Delete(*(FPaths::ProjectSavedDir() / TEXT("SaveGames") / (Run->GetGameSlot(i) + Kept)), false, true, true);
			}
		}

		UGameplayStatics::DeleteGameInSlot(Run->SettingsSlotName, 0);

		Run->GameSlotStem = Notes->Stem;
		Run->SettingsSlotName = Notes->Settings;
		Run->SaveSlotName = Notes->Slot;
		Run->bSaveEnabled = Notes->bSaved;
		Run->Game = Notes->Game;
		Run->Story = Notes->Story;
	} });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

/**
 *  Water taken by force, both ways ("you should be able to steal water from people - like capture - you win you get X L
 *  and if opponent wins they get Y L - inversely someone can come up to me and try to steal my water - I can fight like
 *  when capturing for slave or I can walk away and lose 1 fear point", 26 November). Somebody with no tag is gone for
 *  for what they carry, and beaten: it is the player's, they stand where they stood, and cannot be gone for again. Then
 *  somebody comes for the player's: walked away from, it costs a point of fear and no water; stood up to and lost, it
 *  costs the water.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownRobbingTest, "Ashmarket.Town.Robbing", GutTests::Flags)

bool FTownRobbingTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace StoryTests;

	struct FNotes
	{
		FTownStoryState Story;
		FGutStableState Stable;
		FGutLadderState Ladder;
		FGutWindowState Window;
		int32 Who = INDEX_NONE;
		int32 Other = INDEX_NONE;
		float Waited = 0.0f;
		bool bFailed = false;
	};

	TSharedRef<FNotes> Notes = MakeShared<FNotes>();

	// (Rotgut Row: its drifter stands where he is. The two on Main Street with no tag walk a round.)
	if (!AutomationOpenMap(TEXT("/Game/Town/Lvl_RotgutRow"), true))
	{
		AddError(TEXT("Could not open Rotgut Row's level"));
		return false;
	}

	TArray<FScript::FStep> Steps;

	Steps.Add({ 0.8f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();
		const UTownPlaceData* Place = Town->GetPlace();

		Notes->Story = Run->Story;
		Notes->Stable = Run->Stable;

		Notes->Ladder = Run->Ladder;
		Notes->Window = Run->Window;

		// somebody with forty litres on them, and nobody in a yard
		Run->Stable = FGutStableState();
		Run->Taking = FGutTaking();

		Town->Apply(FString::Printf(TEXT("water-%d"), Town->GetMark(FName("water"))));
		Town->Apply(TEXT("water+40"));

		// (somebody who stands: one who walks a round is not walked up to by the test, and does not come for anybody's water)
		for (int32 i = 0; i < Place->People.Num(); ++i)
		{
			if (!Place->People[i].Taken.IsNone() && Place->People[i].Beat.IsEmpty() && Town->GetMark(Place->People[i].Taken) == 0 && Town->GetPeople().IsValidIndex(i) && Town->GetPeople()[i])
			{
				(Notes->Who == INDEX_NONE ? Notes->Who : Notes->Other) = i;

				if (Notes->Other != INDEX_NONE)
				{
					break;
				}
			}
		}

		// with only one such, it is the one who was robbed who comes back for it
		if (Notes->Other == INDEX_NONE)
		{
			Notes->Other = Notes->Who;
		}

		if (!TestTrue(TEXT("Somebody on Rotgut Row has no tag and stands where they are"), Notes->Who != INDEX_NONE && Notes->Other != INDEX_NONE))
		{
			Notes->bFailed = true;
			return;
		}

		const int32 Held = Town->GetMark(FName("water"));
		const int32 Fear = Town->GetMark(FName("fear"));

		TestTrue(*FString::Printf(TEXT("The player has water on them (%d L)"), Held), Held >= 20);

		const FVector At = Town->GetPeople()[Notes->Who]->GetActorLocation();

		FVector2D Beside(At.X - 105.0f, At.Y);

		for (const FVector2D& Side : { FVector2D(-1.0f, 0.0f), FVector2D(1.0f, 0.0f), FVector2D(0.0f, 1.0f), FVector2D(0.0f, -1.0f) })
		{
			if (Town->IsOpenGround(FVector2D(At.X, At.Y) + (Side * 105.0f)))
			{
				Beside = FVector2D(At.X, At.Y) + (Side * 105.0f);
				break;
			}
		}

		StandOn(Beside, 0.0f);

		Town->bWaysHeld = true;
		Town->Tick(0.0f);
		Town->Interact();

		TestTrue(*FString::Printf(TEXT("Whoever it is can be gone for themselves, or for their water, or left (%d answers)"), Town->GetAnswers().Num()),
			Town->IsTalking() && Town->GetAnswers().Num() == 3 && Town->GetAnswers()[1].Contains(TEXT("Go for the water")));
		TestTrue(TEXT("Going for the water"), Say(TEXT("Go for the water")));

		const FGutTaking Asked = Run->Taking;

		TestTrue(TEXT("It is fought as a taking is, over water"), Asked.bOn && Asked.Kind == 1 && Run->bSandbox);
		TestTrue(*FString::Printf(TEXT("They carry a few litres (%.0f), and the player stands to lose about a third of what is held (%.0f of %d)"), Asked.Carried, Asked.Risked, Held),
			Asked.Carried >= 4.0f && Asked.Carried <= 14.0f && Asked.Risked >= 6.0f && Asked.Risked <= Held * 0.5f);

		// beaten down: settled as it is when the place opens again
		Run->Taking.Outcome = 1;
		Run->bSandbox = false;

		Town->SettleTaking();

		TestEqual(TEXT("What they carried is the player's"), Town->GetMark(FName("water")), Held + FMath::RoundToInt32(Asked.Carried));
		TestEqual(TEXT("And the player is feared a little more for it"), Town->GetMark(FName("fear")), FMath::Min(Fear + 2, 100));
		TestTrue(*FString::Printf(TEXT("The player is told (%s)"), *Town->GetNotice()), Town->GetNotice().Contains(TEXT("is yours")));
		TestTrue(TEXT("They stand where they stood: nobody was taken"), Town->GetPeople()[Notes->Who] != nullptr && Town->GetMark(Place->People[Notes->Who].Taken) == 0 && !Run->Stable.Fighters.Num());

		// and have nothing left to be gone for
		Town->Tick(0.0f);
		Town->Interact();

		TestTrue(*FString::Printf(TEXT("Robbed once, they cannot be robbed again (%d answers)"), Town->GetAnswers().Num()), Town->IsTalking() && Town->GetAnswers().Num() == 2 && !Town->GetAnswers().ContainsByPredicate([](const FString& Answer) { return Answer.Contains(TEXT("Go for the water")); }));

		Say(TEXT("Walk on"));

		TestFalse(TEXT("Left"), Town->IsTalking());

		// The other one comes for the player's water. From a few steps off, if there is clear ground to walk it over.
		const FVector Theirs = Town->GetPeople()[Notes->Other]->GetActorLocation();

		FVector2D From(Theirs.X - 130.0f, Theirs.Y);

		for (const FVector2D& Side : { FVector2D(1.0f, 0.0f), FVector2D(-1.0f, 0.0f), FVector2D(0.0f, 1.0f), FVector2D(0.0f, -1.0f) })
		{
			bool bClear = true;

			for (float Along = 60.0f; Along <= 400.0f && bClear; Along += 40.0f)
			{
				bClear = Town->IsOpenGround(FVector2D(Theirs.X, Theirs.Y) + (Side * Along));
			}

			if (bClear)
			{
				From = FVector2D(Theirs.X, Theirs.Y) + (Side * 400.0f);
				break;
			}
		}

		StandOn(From, 0.0f);

		TestTrue(TEXT("Somebody with no tag comes for the player's water"), Town->StartMugging(Notes->Other) && Town->GetMugger() == Notes->Other);
	}, []() { return IsStreetReady(); } });

	// walked away from
	Steps.Add({ 0.2f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();

		if (Notes->bFailed)
		{
			return;
		}

		const int32 Held = Town->GetMark(FName("water"));
		const int32 Fear = Town->GetMark(FName("fear"));

		TestTrue(*FString::Printf(TEXT("They walk up and say so (%s)"), *Town->GetWords()), Town->IsTalking() && Town->GetMugStage() == 2 && !Town->GetWords().IsEmpty());
		TestTrue(TEXT("It can be stood up to or walked away from"), Town->GetAnswers().Num() == 2 && Town->GetAnswers()[0].Contains(TEXT("Stand and fight")));

		GutTests::Screenshot(TEXT("79_somebody_wants_the_water"));

		TestTrue(TEXT("Walking away from it"), Say(TEXT("Give ground")));

		Town->Tick(0.0f);

		TestFalse(TEXT("Ends it"), Town->IsTalking());
		TestTrue(*FString::Printf(TEXT("The player is told what it cost (%s)"), *Town->GetNotice()), Town->GetNotice().Contains(TEXT("gave ground")));
		TestEqual(TEXT("It costs no water"), Town->GetMark(FName("water")), Held);
		TestEqual(TEXT("And a point of fear"), Town->GetMark(FName("fear")), FMath::Max(Fear - 1, 0));

		Notes->Waited = 0.0f;
	}, [Notes]() { return Notes->bFailed || GetTown()->IsTalking() || (Notes->Waited += GetTown()->GetWorld()->GetDeltaSeconds()) > 15.0f; } });

	// they go back to where they stood; and come again, and are stood up to
	Steps.Add({ 0.2f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();

		if (Notes->bFailed)
		{
			return;
		}

		const float Off = FVector::Dist2D(Town->GetPeople()[Notes->Other]->GetActorLocation(), Town->GetPlace()->People[Notes->Other].Place);

		TestTrue(*FString::Printf(TEXT("Walked away from, they go back to where they stood (%.0f cm off it)"), Off), Town->GetMugStage() == 0 && Off < 10.0f);
		TestTrue(TEXT("They come again"), Town->StartMugging(Notes->Other));

		Notes->Waited = 0.0f;
	}, [Notes]() { return Notes->bFailed || GetTown()->GetMugStage() == 0 || (Notes->Waited += GetTown()->GetWorld()->GetDeltaSeconds()) > 20.0f; } });

	Steps.Add({ 0.2f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		if (!Notes->bFailed && TestTrue(TEXT("And say so again"), Town->IsTalking() && Town->GetMugStage() == 2))
		{
			const int32 Held = Town->GetMark(FName("water"));
			const int32 Fear = Town->GetMark(FName("fear"));

			TestTrue(TEXT("Standing up to it"), Say(TEXT("Stand and fight")));

			const FGutTaking Asked = Run->Taking;

			TestTrue(*FString::Printf(TEXT("It is fought over the player's water (%.0f L of %d at stake)"), Asked.Risked, Held), Asked.bOn && Asked.Kind == 2 && Asked.Risked >= 6.0f);

			// and lost
			Run->Taking.Outcome = 3;
			Run->bSandbox = false;

			Town->SettleTaking();

			TestEqual(TEXT("Lost, it costs the water"), Town->GetMark(FName("water")), Held - FMath::RoundToInt32(Asked.Risked));
			TestEqual(TEXT("And a point of fear"), Town->GetMark(FName("fear")), FMath::Max(Fear - 1, 0));
			TestTrue(*FString::Printf(TEXT("The player is told (%s)"), *Town->GetNotice()), Town->GetNotice().Contains(TEXT("put you down")));
		}

		Town->bWaysHeld = false;

		Run->Story = Notes->Story;
		Run->Stable = Notes->Stable;
		Run->Ladder = Notes->Ladder;
		Run->Window = Notes->Window;
		Run->Taking = FGutTaking();
	}, [Notes]() { return Notes->bFailed || GetTown()->IsTalking() || (Notes->Waited += GetTown()->GetWorld()->GetDeltaSeconds()) > 25.0f; } });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

/**
 *  The player's own body ("we need a health status - food, water, injuries ... and ways to satisfy: buy tea, use own
 *  water, beer?, buy food, eat dead slaves (jerky) - let's keep him on his toes", 26 November). Thirst and hunger come
 *  on as the town is walked and are said on the screen; a litre of the player's own water, jerky, beer and a binding
 *  each take off what they take off; at the worst the player goes down in the street and comes round lighter; and a
 *  body that is dry or hurt brings less to a fight.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownNeedsTest, "Ashmarket.Town.Needs", GutTests::Flags)

bool FTownNeedsTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace StoryTests;

	if (!AutomationOpenMap(TEXT("/Game/Town/Lvl_PoolStreet"), true))
	{
		AddError(TEXT("Could not open Pool Street's level"));
		return false;
	}

	TArray<FScript::FStep> Steps;

	Steps.Add({ 0.8f, [this]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		const FGutNeeds NeedsWas = Run->Needs;
		const FTownStoryState StoryWas = Run->Story;
		const FGutLadderState LadderWas = Run->Ladder;
		const FGutWindowState WindowWas = Run->Window;
		const FGutStableState StableWas = Run->Stable;
		const TArray<FGutBagItem> BagWas = Run->Bag;
		const bool bLadderWas = Run->bLadderStarted;
		const bool bOneWas = Run->IsOnePurse();
		const bool bClockWas = Town->bNeedsClock;

		// somebody with no fight ahead of them, one purse, and ten litres in it
		const bool bSharesWas = Run->bSharesWaterInTests;

		Run->bLadderStarted = false;
		Run->Stable = FGutStableState();
		Run->Bag.Reset();
		Run->bSharesWaterInTests = true;
		Run->ShareWater();

		Town->Apply(FString::Printf(TEXT("water-%d"), Town->GetMark(FName("water"))));
		Town->Apply(TEXT("water+10"));

		Town->bNeedsClock = true;
		Run->Needs = FGutNeeds();

		TArray<ATownGameMode::FTownNeed> Told = Town->GetNeeds();

		TestTrue(TEXT("Somebody who wants for nothing is watered, fed and sound"), Told.Num() == 3 && Told[0].Words == TEXT("watered") && Told[1].Words == TEXT("fed") && Told[2].Words == TEXT("sound") && Told[0].Level == 0);

		// Twelve minutes of walking.
		Town->UpdateNeeds(720.0f);

		TestTrue(*FString::Printf(TEXT("Twelve minutes of walking the town and they are dry (%.0f), and not yet hungry (%.0f)"), Run->Needs.Thirst, Run->Needs.Hunger),
			FMath::IsNearlyEqual(Run->Needs.Thirst, 50.0f, 0.5f) && Run->Needs.Hunger < 35.0f && Town->GetNeeds()[0].Words == TEXT("dry"));

		Town->UpdateNeeds(360.0f);

		TestTrue(*FString::Printf(TEXT("Eighteen minutes, and they are thirsty, and told so with what to do about it (%s)"), *Town->GetNotice()),
			Town->GetNeeds()[0].Words == TEXT("thirsty") && Town->GetNeeds()[0].Level == 2 && Town->GetNotice().Contains(TEXT("You are thirsty")) && Town->GetNotice().Contains(TEXT("bag")));

		// and nobody thirsty runs
		Town->GetWalker()->SetJogging(true);
		Town->GetWalker()->SetRunning(true);
		Town->UpdateNeeds(0.01f);

		TestTrue(TEXT("Thirsty, they jog and do not run"), Town->GetWalker()->IsJogging() && !Town->GetWalker()->IsRunning());

		Town->GetWalker()->SetJogging(false);

		// a body that is dry brings less wind to a fight, and one that is hurt less to lose
		FGutNeeds Worst;
		Worst.Thirst = 100.0f;
		Worst.Hurt = 100.0f;

		TestTrue(*FString::Printf(TEXT("Thirsty, wind comes back slower in a fight (%.2f of it)"), Run->Needs.GetWind()), Run->Needs.GetWind() < 0.8f && Run->Needs.GetWind() > 0.6f);
		TestTrue(TEXT("At the worst, three fifths of the wind and three fifths of the health; wanting for nothing, all of both"),
			FMath::IsNearlyEqual(Worst.GetWind(), 0.6f, 0.01f) && FMath::IsNearlyEqual(Worst.GetHealth(), 0.6f, 0.01f) && FGutNeeds().GetWind() == 1.0f && FGutNeeds().GetHealth() == 1.0f);

		// the bag: the water in it can be drunk
		Town->ToggleBag();

		const auto Find = [Town](ETownBagKind Kind, const TCHAR* Name)
		{
			const TArray<FTownBagLine> Things = Town->GetBagLines();

			return Things.IndexOfByPredicate([Kind, Name](const FTownBagLine& Thing) { return Thing.Kind == Kind && Thing.Name.Contains(Name); });
		};

		const int32 Water = Find(ETownBagKind::Water, TEXT("Water"));

		if (TestTrue(TEXT("The bag has the player's water in it, to be drunk"), Town->IsBagOpen() && Water != INDEX_NONE && Town->GetBagLines()[Water].bCanUse && Town->GetBagLines()[Water].Verb.Contains(TEXT("drink"))))
		{
			TestTrue(TEXT("A litre of it is drunk"), Town->UseFromBag(Water));
			TestTrue(*FString::Printf(TEXT("It takes most of a thirst off (%.0f) and is a litre gone (%d L): %s"), Run->Needs.Thirst, Town->GetMark(FName("water")), *Town->GetShopSaid()),
				FMath::IsNearlyEqual(Run->Needs.Thirst, 30.0f, 0.5f) && Town->GetMark(FName("water")) == 9 && Town->GetShopSaid().Contains(TEXT("drunk")));

			TestTrue(TEXT("And another"), Town->UseFromBag(Water) && Run->Needs.Thirst == 0.0f && Town->GetMark(FName("water")) == 8);
			TestFalse(TEXT("Somebody who is not thirsty does not drink what everything is paid in"), Town->UseFromBag(Water));
			TestTrue(*FString::Printf(TEXT("And is told why (%s)"), *Town->GetShopSaid()), Town->GetShopSaid().Contains(TEXT("not thirsty")) && Town->GetMark(FName("water")) == 8);
		}

		// jerky fills, and is salt
		Run->Needs.Hunger = 70.0f;
		Run->AddToBag(FName("jerky"), 1);

		const int32 Jerky = Find(ETownBagKind::Good, TEXT("Jerky"));

		if (TestTrue(TEXT("Jerky can be eaten by somebody who is hungry"), Jerky != INDEX_NONE && Town->GetBagLines()[Jerky].bCanUse))
		{
			TestTrue(TEXT("Eaten"), Town->UseFromBag(Jerky));
			TestTrue(*FString::Printf(TEXT("It takes half a hunger off (%.0f), leaves them a little drier (%.0f), and is out of the bag"), Run->Needs.Hunger, Run->Needs.Thirst),
				FMath::IsNearlyEqual(Run->Needs.Hunger, 35.0f, 0.5f) && FMath::IsNearlyEqual(Run->Needs.Thirst, 8.0f, 0.5f) && Run->GetBagCount(FName("jerky")) == 0);
		}

		// beer is wet, and dulls a hurt; a binding takes a third off one
		Run->Needs.Thirst = 40.0f;
		Run->Needs.Hurt = 50.0f;
		Run->AddToBag(FName("beer"), 1);
		Run->AddToBag(FName("splint"), 1);

		const int32 Beer = Find(ETownBagKind::Good, TEXT("beer"));

		if (TestTrue(TEXT("Beer can be drunk"), Beer != INDEX_NONE && Town->GetBagLines()[Beer].bCanUse))
		{
			TestTrue(TEXT("Drunk"), Town->UseFromBag(Beer));
			TestTrue(*FString::Printf(TEXT("It takes some thirst off (%.0f) and a little of a hurt (%.0f)"), Run->Needs.Thirst, Run->Needs.Hurt), FMath::IsNearlyEqual(Run->Needs.Thirst, 20.0f, 0.5f) && FMath::IsNearlyEqual(Run->Needs.Hurt, 42.0f, 0.5f));
		}

		const int32 Splint = Find(ETownBagKind::Good, TEXT("Splint"));

		if (TestTrue(TEXT("A binding can be put on a body that is hurt, with no fight ahead of it"), Splint != INDEX_NONE && Town->GetBagLines()[Splint].bCanUse))
		{
			TestTrue(TEXT("Bound on"), Town->UseFromBag(Splint));
			TestTrue(*FString::Printf(TEXT("It takes a third off a hurt (%.0f)"), Run->Needs.Hurt), FMath::IsNearlyEqual(Run->Needs.Hurt, 7.0f, 0.5f) && Town->GetNeeds()[2].Words == TEXT("sound"));
		}

		// bread is no use to somebody who is not hungry and has no fight ahead of them
		Run->Needs.Hunger = 0.0f;
		Run->AddToBag(FName("bread"), 1);

		const int32 Bread = Find(ETownBagKind::Good, TEXT("bread"));

		TestTrue(TEXT("Bread keeps, for somebody who is not hungry and has no fight ahead"), Bread != INDEX_NONE && !Town->GetBagLines()[Bread].bCanUse);

		Town->CloseShop();

		// at the worst they go down in the street, and come round lighter
		const int32 Held = Town->GetMark(FName("water"));
		const int32 Fear = Town->GetMark(FName("fear"));

		Run->Needs.Thirst = 99.9f;

		Town->UpdateNeeds(2.0f);

		TestTrue(*FString::Printf(TEXT("Parched past bearing, they go down in the street (%s)"), *Town->GetNotice()), Town->GetNotice().Contains(TEXT("went down in the street")));
		TestTrue(*FString::Printf(TEXT("And come round with five litres gone (%d of %d), feared a point less, and thirsty still (%.0f)"), Town->GetMark(FName("water")), Held, Run->Needs.Thirst),
			Town->GetMark(FName("water")) == FMath::Max(Held - 5, 0) && Town->GetMark(FName("fear")) == FMath::Max(Fear - 1, 0) && FMath::IsNearlyEqual(Run->Needs.Thirst, 60.0f, 0.5f));

		GutTests::Screenshot(TEXT("80_went_down_in_the_street"));

		Town->bNeedsClock = bClockWas;

		Run->Needs = NeedsWas;
		Run->Story = StoryWas;
		Run->Bag = BagWas;
		Run->bLadderStarted = bLadderWas;

		if (!bOneWas)
		{
			Run->ForgetPurse();
		}

		Run->bSharesWaterInTests = bSharesWas;

		Run->Ladder = LadderWas;
		Run->Window = WindowWas;
		Run->Stable = StableWas;
	}, []() { return IsStreetReady(); } });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

/**
 *  Ashmarket.Look.Tied   somebody taken, with their wrists tied, walked along behind the player and stopped: pictured
 *                        from the side as they walk, and at moments after they stop. ("Serious issues with rendering
 *                        her arms - maybe her hands tied behind her back", his video of 26 November, in which an elbow
 *                        jumps out as she stops.) Pictures only: it is looked at, not judged by the test.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownLookTiedTest, "Ashmarket.Look.Tied", GutTests::Flags)

bool FTownLookTiedTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace StoryTests;

	if (!FApp::CanEverRender())
	{
		AddInfo(TEXT("Nothing is drawn in this run: run with --render"));
		return true;
	}

	struct FNotes
	{
		FTownStoryState Story;
		FGutStableState Stable;
		TWeakObjectPtr<ACameraActor> Camera;
		FVector Ahead = FVector::ForwardVector;
		float Walked = 0.0f;
		bool bFailed = false;

		int32 ArmFrames = 0;
		FVector LastArm[4] = {};
		double LargestArmStep = 0.0;

		/** Where the camera is, round the captive from their own back: a quarter turn is their side */
		float Round = 80.0f;
	};

	TSharedRef<FNotes> Notes = MakeShared<FNotes>();

	if (!AutomationOpenMap(TEXT("/Game/Town/Lvl_MainStreet"), true))
	{
		AddError(TEXT("Could not open Main Street's level"));
		return false;
	}

	// the camera three metres off the captive, round them from their own back by so much, at the height of their chest
	const auto Look = [Notes]()
	{
		const ATownGameMode* Town = GetTown();
		const AGutFighter* Tied = Town->GetTowBody(0);

		if (ACameraActor* Seen = Notes->Camera.Get(); Seen && Tied)
		{
			const FVector At = Tied->GetActorLocation() + FVector(0.0f, 0.0f, 10.0f);
			const FVector From = At + (FRotator(0.0f, Tied->GetActorRotation().Yaw + 180.0f + Notes->Round, 0.0f).Vector() * 300.0f);

			Seen->SetActorLocationAndRotation(From, (At - From).Rotation());
			Seen->GetCameraComponent()->SetFieldOfView(42.0f);
			Seen->GetCameraComponent()->SetConstraintAspectRatio(false);
		}
	};

	TArray<FScript::FStep> Steps;

	Steps.Add({ 0.8f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();
		const UTownPlaceData* Place = Town->GetPlace();

		Notes->Story = Run->Story;
		Notes->Stable = Run->Stable;

		Run->Stable = FGutStableState();
		Run->Taking = FGutTaking();

		const int32 Who = Place->People.IndexOfByPredicate([Town](const FTownPerson& Person)
		{
			// (somebody with no tag, who can be taken hold of: not somebody a mission has given a mark to be fought under,
			// as Sergeant Rook has since 4 December)
			return !Person.Taken.IsNone() && Town->GetMark(Person.Taken) == 0 && Person.Lines.ContainsByPredicate([](const FTownLine& Line)
			{
				return Line.Answers.ContainsByPredicate([](const FTownAnswer& Answer) { return Answer.Deed == ETownDeed::Take; });
			});
		});

		Town->bWaysHeld = true;

		if (!TestTrue(TEXT("Somebody with no tag is gone for"), Who != INDEX_NONE && Town->GoFor(Who, 0)))
		{
			Notes->bFailed = true;
			return;
		}

		Run->Taking.Outcome = 1;
		Run->bSandbox = false;
	}, []() { return IsStreetReady(); } });

	Steps.Add({ 0.2f, [this]() { AutomationOpenMap(TEXT("/Game/Town/Lvl_MainStreet"), true); } });

	Steps.Add({ 3.5f, [this, Notes, Look]()
	{
		ATownGameMode* Town = GetTown();

		if (Notes->bFailed || !TestTrue(TEXT("They are behind the player with their wrists tied"), Town->GetTowBody(0) && Town->GetTowBody(0)->IsBound()))
		{
			Notes->bFailed = true;
			return;
		}

		Notes->Camera = Town->GetWorld()->SpawnActor<ACameraActor>();

		if (APlayerController* Eyes = UGameplayStatics::GetPlayerController(Town, 0))
		{
			Eyes->SetViewTarget(Notes->Camera.Get());
		}

		// up the street, which runs north
		Notes->Ahead = FVector(0.0f, 1.0f, 0.0f);
		Notes->Walked = 0.0f;

		Look();
	}, []() { return IsStreetReady(); } });

	// walked for three and a half seconds, pictured twice on the way
	for (int32 Shot = 0; Shot < 2; ++Shot)
	{
		Steps.Add({ 0.0f, [this, Notes, Look, Shot]()
		{
			if (!Notes->bFailed)
			{
				Look();
				GutTests::Screenshot(*FString::Printf(TEXT("tied_%02d_walking"), Shot + 1));
			}
		}, [Notes, Look, Shot]()
		{
			if (Notes->bFailed)
			{
				return true;
			}

			GetTown()->GetWalker()->AddMovementInput(Notes->Ahead, 1.0f);
			Look();

			return (Notes->Walked += GetTown()->GetWorld()->GetDeltaSeconds()) > (Shot == 0 ? 2.2f : 3.5f);
		} });
	}

	// and stopped: pictured as they come to a stand, and after
	const float After[] = { 0.1f, 0.15f, 0.2f, 0.25f, 0.5f, 1.3f };

	for (int32 Shot = 0; Shot < UE_ARRAY_COUNT(After); ++Shot)
	{
		Steps.Add({ After[Shot], [this, Notes, Look, Shot]()
		{
			if (!Notes->bFailed)
			{
				Look();
				GutTests::Screenshot(*FString::Printf(TEXT("tied_%02d_stopped"), Shot + 3));
			}
		} });
	}

	// Track both elbows and wrists relative to the chest through an idle breathing cycle.
	Steps.Add({ 0.0f, [this, Notes]()
	{
		if (!Notes->bFailed)
		{
			TestTrue(*FString::Printf(TEXT("Resting arms stay steady over 60 frames (largest step %.2f cm)"), Notes->LargestArmStep), Notes->LargestArmStep < 1.0);
		}
	}, [Notes]()
	{
		if (Notes->bFailed)
		{
			return true;
		}
		const USkeletalMeshComponent* Mesh = GetTown()->GetTowBody(0)->GetShownMesh();
		const FTransform Chest = Mesh->GetSocketTransform(TEXT("spine_03"), RTS_Component);
		const FName Bones[] = { TEXT("hand_l"), TEXT("hand_r"), TEXT("lowerarm_l"), TEXT("lowerarm_r") };
		for (int32 i = 0; i < UE_ARRAY_COUNT(Bones); ++i)
		{
			const FVector At = Chest.InverseTransformPosition(Mesh->GetSocketTransform(Bones[i], RTS_Component).GetLocation());
			if (Notes->ArmFrames)
			{
				Notes->LargestArmStep = FMath::Max(Notes->LargestArmStep, FVector::Distance(At, Notes->LastArm[i]));
			}
			Notes->LastArm[i] = At;
		}
		return ++Notes->ArmFrames >= 60;
	} });

	// and standing, from behind and from the other side
	const TPair<const TCHAR*, float> Sides[] = { { TEXT("tied_09_from_behind"), 0.0f }, { TEXT("tied_10_from_behind_left"), -35.0f }, { TEXT("tied_11_from_the_other_side"), -90.0f } };

	for (const TPair<const TCHAR*, float>& Side : Sides)
	{
		Steps.Add({ 0.3f, [Notes, Look, Side]()
		{
			if (!Notes->bFailed)
			{
				Notes->Round = Side.Value;
				Look();
			}
		} });

		Steps.Add({ 0.3f, [Notes, Side]()
		{
			if (!Notes->bFailed)
			{
				GutTests::Screenshot(Side.Key);
			}
		} });
	}

	Steps.Add({ 0.5f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		Town->bWaysHeld = false;

		Run->Story = Notes->Story;
		Run->Stable = Notes->Stable;
		Run->Taking = FGutTaking();
	} });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

#endif

/**
 *  Ashmarket.Town.Bump   walking into somebody: the player is stood in front of one of Main Street's Wardens and walks at
 *                        him. He says something, steps aside onto open ground, the Wardens think a point less of the
 *                        player (once, however many times it is done), and he goes back to his mark when the player
 *                        has gone. ("bumping into people should shove them out of the way", 25 November.)
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownBumpTest, "Ashmarket.Town.Bump", GutTests::Flags)

bool FTownBumpTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace StoryTests;

	struct FNotes
	{
		FTownStoryState Story;
		int32 Who = INDEX_NONE;
		int32 Stood = 0;
		FVector2D From = FVector2D::ZeroVector;
		FVector2D Toward = FVector2D::ZeroVector;
		float Walked = 0.0f;
	};

	TSharedRef<FNotes> Notes = MakeShared<FNotes>();

	if (!AutomationOpenMap(TEXT("/Game/Town/Lvl_MainStreet"), true))
	{
		AddError(TEXT("Could not open Main Street's level"));
		return false;
	}

	TArray<FScript::FStep> Steps;

	Steps.Add({ 0.8f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();
		const UTownPlaceData* Place = Town->GetPlace();

		Notes->Story = GetRun()->Story;

		// a Warden who can be walked up to: open ground a body's reach from him on some side
		for (int32 i = 0; i < Place->People.Num() && Notes->Who == INDEX_NONE; ++i)
		{
			const FTownPerson& Person = Place->People[i];

			if (Person.Of != FName("wardens") || Person.Bumped.IsEmpty() || !Person.Beat.IsEmpty() || !Town->GetPeople().IsValidIndex(i) || !Town->GetPeople()[i])
			{
				continue;
			}

			const FVector2D At(Person.Place.X, Person.Place.Y);

			for (const FVector2D& Side : { FVector2D(1.0f, 0.0f), FVector2D(-1.0f, 0.0f), FVector2D(0.0f, 1.0f), FVector2D(0.0f, -1.0f) })
			{
				if (Town->IsOpenGround(At + (Side * 130.0f)) && Town->IsOpenGround(At + (Side * 100.0f)) && Town->IsOpenGround(At - (Side * 90.0f)))
				{
					Notes->Who = i;
					Notes->From = At + (Side * 130.0f);
					Notes->Toward = Side * -1.0f;
					break;
				}
			}
		}

		if (!TestTrue(TEXT("There is a Warden on Main Street who can be walked up to"), Notes->Who != INDEX_NONE))
		{
			return;
		}

		Notes->Stood = Town->GetMark(FName("st.wardens"));

		StandOn(Notes->From, FVector(Notes->Toward.X, Notes->Toward.Y, 0.0f).Rotation().Yaw);
	}, []() { return IsStreetReady(); } });

	// walks at him until he says something, or for three seconds
	Steps.Add({ 0.1f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();

		if (Notes->Who == INDEX_NONE)
		{
			return;
		}

		const FTownPerson& Person = Town->GetPlace()->People[Notes->Who];
		const FTownCall* Bark = Town->GetBark();

		if (TestNotNull(TEXT("Walked into, he says something"), Bark))
		{
			TestTrue(*FString::Printf(TEXT("It is one of his own lines, under his name (%s: %s)"), *Bark->Speaker, *Bark->Words),
				Bark->Speaker == Person.Name && Person.Bumped.ContainsByPredicate([Bark](const FTownBark& One) { return One.Words == Bark->Words; }));
			TestTrue(TEXT("And it is what is shown as called over the place while he says it"), Town->GetCall() == Bark);
		}

		TestEqual(TEXT("The Wardens think a point less of whoever shoves one of theirs"), Town->GetMark(FName("st.wardens")), Notes->Stood - 1);
		TestTrue(*FString::Printf(TEXT("And the player is told so (%s)"), *Town->GetNotice()), Town->GetNotice().Contains(Person.Name));
		TestTrue(TEXT("He steps aside"), Town->IsAside(Notes->Who) && Town->IsPersonLed(Notes->Who));

		GutTests::Screenshot(TEXT("73_walked_into"));
	}, [Notes]()
	{
		ATownGameMode* Town = GetTown();

		if (Notes->Who == INDEX_NONE)
		{
			return true;
		}

		Town->GetWalker()->AddMovementInput(FVector(Notes->Toward.X, Notes->Toward.Y, 0.0f), 1.0f);

		Notes->Walked += Town->GetWorld()->GetDeltaSeconds();

		return Town->GetBark() != nullptr || Notes->Walked >= 3.0f;
	} });

	Steps.Add({ 2.0f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();

		if (Notes->Who == INDEX_NONE)
		{
			return;
		}

		const FTownPerson& Person = Town->GetPlace()->People[Notes->Who];
		const float Off = FVector::Dist2D(Town->GetPeople()[Notes->Who]->GetActorLocation(), Person.Place);

		TestTrue(*FString::Printf(TEXT("He has stepped aside from where he stood (%.0f cm)"), Off), Off > 16.0f && Off <= 26.0f);
		TestTrue(*FString::Printf(TEXT("Onto open ground")), Town->IsOpenGround(FVector2D(Town->GetPeople()[Notes->Who]->GetActorLocation())));
		TestTrue(TEXT("And where he is to be spoken to is where he now stands"), FVector::Dist2D(Town->GetPersonStood(Notes->Who), Town->GetPeople()[Notes->Who]->GetActorLocation()) < 1.0f);

		GutTests::Screenshot(TEXT("74_stepped_aside"));

		// walked into again: something said, nothing more lost
		TestTrue(TEXT("He can be walked into again"), Town->Bump(Notes->Who));
		TestEqual(TEXT("And the Wardens do not count it twice on one visit"), Town->GetMark(FName("st.wardens")), Notes->Stood - 1);

		// and the player goes off up the street
		StandOn(Notes->From - (Notes->Toward * 600.0f), 0.0f);
	}, [Notes]() { return Notes->Who == INDEX_NONE || !GetTown()->IsPersonLed(Notes->Who); } });

	Steps.Add({ 0.3f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();

		if (Notes->Who != INDEX_NONE)
		{
			const FTownPerson& Person = Town->GetPlace()->People[Notes->Who];
			const AGutFighter* Body = Town->GetPeople()[Notes->Who];

			TestTrue(*FString::Printf(TEXT("When the player has gone he is back on his mark (%.0f cm off it)"), FVector::Dist2D(Body->GetActorLocation(), Person.Place)),
				FVector::Dist2D(Body->GetActorLocation(), Person.Place) < 8.0f && !Town->IsAside(Notes->Who));
			TestTrue(TEXT("Facing as he did"), FMath::Abs(FRotator::NormalizeAxis(Body->GetActorRotation().Yaw - Person.Facing)) < 3.0f);
		}

		GetRun()->Story = Notes->Story;
	}, [Notes]()
	{
		const ATownGameMode* Town = GetTown();

		// (he goes back when whoever shoved him is well gone, and three seconds after the last of it)
		return Notes->Who == INDEX_NONE || (!Town->IsAside(Notes->Who) && !Town->IsPersonLed(Notes->Who));
	} });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

/**
 *  Ashmarket.Look.Kept   pictures of what is kept and carried: the yard's rack with one of everything on it, and the bag
 *                        at the player's hip from the front, the side and behind. Asserts only that they are there.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownLookKeptTest, "Ashmarket.Look.Kept", GutTests::Flags)

bool FTownLookKeptTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace StoryTests;

	struct FNotes
	{
		TArray<FGutBagItem> Rack;
		TWeakObjectPtr<ACameraActor> Camera;
	};

	TSharedRef<FNotes> Notes = MakeShared<FNotes>();

	if (!AutomationOpenMap(TEXT("/Game/Town/Lvl_Yard"), true))
	{
		AddError(TEXT("Could not open the yard's level"));
		return false;
	}

	const auto LookFrom = [Notes](const FVector& From, const FVector& At, float FieldOfView)
	{
		if (ACameraActor* Seen = Notes->Camera.Get())
		{
			Seen->SetActorLocationAndRotation(From, (At - From).Rotation());
			Seen->GetCameraComponent()->SetFieldOfView(FieldOfView);
			Seen->GetCameraComponent()->SetConstraintAspectRatio(false);
		}
	};

	TArray<FScript::FStep> Steps;

	Steps.Add({ 1.0f, [this, Notes, LookFrom]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();
		UWorld* World = Town->GetWorld();

		Notes->Rack = Run->Rack;
		Run->Rack.Reset();

		for (const TCHAR* Good : { TEXT("bread"), TEXT("tea"), TEXT("splint"), TEXT("DA_Gut_Armor_RubberVest"), TEXT("flask"), TEXT("smokes"), TEXT("scrap") })
		{
			Run->AddToRack(FName(Good), FCString::Strcmp(Good, TEXT("bread")) == 0 ? 2 : 1);
		}

		Town->ShowRackNow();

		TestTrue(*FString::Printf(TEXT("What is kept is on the shelves (%d things)"), Town->GetRackThings().Num()), Town->GetRackThings().Num() >= 5);

		Notes->Camera = World->SpawnActor<ACameraActor>();

		if (APlayerController* Eyes = World->GetFirstPlayerController())
		{
			Eyes->SetViewTarget(Notes->Camera.Get());

			if (AHUD* Words = Eyes->GetHUD())
			{
				Words->bShowHUD = false;
			}
		}

		// the rack, from where somebody stands to use it and a little to one side
		FVector Middle = FVector::ZeroVector;

		for (const AActor* Thing : Town->GetRackThings())
		{
			Middle += Thing->GetActorLocation() / Town->GetRackThings().Num();
		}

		const UTownPlaceData* Place = Town->GetPlace();
		const int32 Door = Place->Doors.IndexOfByPredicate([](const FTownDoor& One) { return One.Deed == ETownDeed::Rack; });
		const FVector Stood = Place->Doors.IsValidIndex(Door) ? Place->Doors[Door].Place : Middle;
		const FVector Out = (FVector(Stood.X, Stood.Y, Middle.Z) - Middle).GetSafeNormal2D();

		// the player out of the way of it
		StandOn(FVector2D(Stood.X, Stood.Y) + (FVector2D(Out.X, Out.Y) * 260.0f) + (FVector2D(-Out.Y, Out.X) * 260.0f), 0.0f);

		LookFrom(Middle + (Out * 190.0f) + (FVector(-Out.Y, Out.X, 0.0f) * 60.0f) + FVector(0.0f, 0.0f, 45.0f), Middle, 60.0f);
	}, []() { return IsStreetReady(); } });

	Steps.Add({ 0.6f, []() { GutTests::Screenshot(TEXT("kept_01_the_rack")); } });

	const TPair<const TCHAR*, FVector> Sides[] =
	{
		{ TEXT("kept_02_bag_from_the_front"), FVector(210.0f, -60.0f, 10.0f) },
		{ TEXT("kept_03_bag_from_its_side"), FVector(0.0f, -200.0f, 0.0f) },
		{ TEXT("kept_04_bag_from_behind"), FVector(-200.0f, -80.0f, 20.0f) },
		{ TEXT("kept_05_bag_close"), FVector(60.0f, -110.0f, -10.0f) },
	};

	for (const TPair<const TCHAR*, FVector>& Side : Sides)
	{
		Steps.Add({ 0.5f, [this, Side, LookFrom]()
		{
			const AGutFighter* Walker = GetTown()->GetWalker();

			TestTrue(TEXT("The player's bag is on them"), Walker->BagMesh && Walker->BagMesh->IsVisible() && Walker->BagMesh->GetStaticMesh());

			const FVector Hips = Walker->GetActorLocation() + FVector(0.0f, 0.0f, 5.0f);

			LookFrom(Hips + Walker->GetActorTransform().TransformVector(Side.Value), Hips, FCString::Strstr(Side.Key, TEXT("close")) ? 50.0f : 44.0f);
		} });

		Steps.Add({ 0.5f, [Side]() { GutTests::Screenshot(Side.Key); } });
	}

	// And the strap, at the height of the chest and from all four sides: it was looked at from in front and from behind
	// only, and from the side it stood a hand's width off the chest and the back ("strap needs adjustment", 26 November).
	const TPair<const TCHAR*, FVector> Round[] =
	{
		{ TEXT("kept_06_strap_from_the_left"), FVector(0.0f, -250.0f, 0.0f) },
		{ TEXT("kept_07_strap_from_the_right"), FVector(0.0f, 250.0f, 0.0f) },
		{ TEXT("kept_08_strap_from_the_front"), FVector(250.0f, 0.0f, 0.0f) },
		{ TEXT("kept_09_strap_from_behind"), FVector(-250.0f, 0.0f, 0.0f) },
	};

	for (const TPair<const TCHAR*, FVector>& Side : Round)
	{
		Steps.Add({ 0.5f, [Side, LookFrom]()
		{
			const AGutFighter* Walker = GetTown()->GetWalker();
			const FVector Chest = Walker->GetActorLocation() + FVector(0.0f, 0.0f, 30.0f);

			LookFrom(Chest + Walker->GetActorTransform().TransformVector(Side.Value), Chest, 40.0f);
		} });

		Steps.Add({ 0.5f, [Side]() { GutTests::Screenshot(Side.Key); } });
	}

	Steps.Add({ 0.1f, [Notes]()
	{
		GetRun()->Rack = Notes->Rack;
		GetTown()->ShowRackNow();
	} });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

/**
 *  Ashmarket.Town.Taking  somebody with no tag: one of Main Street's two nameless walkers is walked up to, has something
 *                         to say and can be gone for; the run then knows who is being taken and under which mark. Then
 *                         the three ways it can come out are settled as a place opens: taken (the player's, in tow, an
 *                         owner now), dead, and got away with some of the player's water.
 *  Ashmarket.Gut.Taking   the fight itself, in the dead end: both bare-handed, and over the moment whoever is being
 *                         taken is beaten down to the share of their health they give up at, alive.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownTakingTest, "Ashmarket.Town.Taking", GutTests::Flags)

bool FTownTakingTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace StoryTests;

	struct FNotes
	{
		FTownStoryState Story;
		FGutStableState Stable;
		FGutTaking Asked;
		TWeakObjectPtr<AGutFighter> Blocker;
		FVector Start = FVector::ZeroVector;
		double MinimumGap = TNumericLimits<double>::Max();
		float Followed = 0.0f;
		bool bWarned = false;
		int32 Who = INDEX_NONE;
	};

	TSharedRef<FNotes> Notes = MakeShared<FNotes>();

	if (!AutomationOpenMap(TEXT("/Game/Town/Lvl_MainStreet"), true))
	{
		AddError(TEXT("Could not open Main Street's level"));
		return false;
	}

	TArray<FScript::FStep> Steps;

	Steps.Add({ 0.8f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();
		const UTownPlaceData* Place = Town->GetPlace();

		Notes->Story = Run->Story;
		Notes->Stable = Run->Stable;

		Run->Stable = FGutStableState();
		Run->Taking = FGutTaking();

		Notes->Who = Place->People.IndexOfByPredicate([Town](const FTownPerson& Person)
		{
			// (somebody with no tag, who can be taken hold of: not somebody a mission has given a mark to be fought under,
			// as Sergeant Rook has since 4 December)
			return !Person.Taken.IsNone() && Town->GetMark(Person.Taken) == 0 && Person.Lines.ContainsByPredicate([](const FTownLine& Line)
			{
				return Line.Answers.ContainsByPredicate([](const FTownAnswer& Answer) { return Answer.Deed == ETownDeed::Take; });
			});
		});

		if (!TestTrue(TEXT("Somebody on Main Street has no tag"), Notes->Who != INDEX_NONE && Town->GetPeople().IsValidIndex(Notes->Who) && Town->GetPeople()[Notes->Who]))
		{
			Notes->Who = INDEX_NONE;
			return;
		}

		const FVector At = Town->GetPeople()[Notes->Who]->GetActorLocation();

		StandOn(FVector2D(At.X - 105.0f, At.Y), 0.0f);

		Town->bWaysHeld = true;
		Town->Tick(0.0f);

		TestEqual(TEXT("Whoever it is can be walked up to"), Town->GetPersonInReach(), Notes->Who);

		Town->Interact();

		TestTrue(*FString::Printf(TEXT("They have something to say (%s)"), *Town->GetWords()), Town->IsTalking() && !Town->GetWords().IsEmpty());
		TestTrue(TEXT("And can be gone for, robbed, or left"), Town->GetAnswers().Num() == 3 && Town->GetAnswers()[0].Contains(TEXT("Take hold")));
		TestTrue(TEXT("Going for them"), Say(TEXT("Take hold")));

		TestTrue(TEXT("The run knows somebody is being taken"), Run->Taking.bOn && Run->Taking.Outcome == 0);
		TestEqual(TEXT("Under the mark that says they are gone from where they stood"), Run->Taking.Mark, Place->People[Notes->Who].Taken);
		TestTrue(*FString::Printf(TEXT("Who has a name out of the cage's own (%s) and not much in them (%d, %d, %d, %d)"), *Run->Taking.Who.FighterName.ToString(),
			Run->Taking.Who.Strength, Run->Taking.Who.Speed, Run->Taking.Who.Nerve, Run->Taking.Who.Cunning),
			!Run->Taking.Who.FighterName.IsEmpty() && Run->Taking.Who.Strength <= 2 && Run->Taking.Who.Speed <= 2 && Run->Taking.Who.bOwned);
		TestTrue(TEXT("It is fought as a fight of its own: nobody's ladder, bet or yard"), Run->bSandbox && !Run->bStable && !Run->bWindow && !Run->bAtDoor);
		TestFalse(TEXT("Nothing is settled before it is fought"), Run->Stable.bStarted);

		Notes->Asked = Run->Taking;

		// beaten down and taken: settled as the place opens again
		Run->Taking.Outcome = 1;
		Run->bSandbox = false;
	}, []() { return IsStreetReady(); } });

	Steps.Add({ 0.2f, [this]() { AutomationOpenMap(TEXT("/Game/Town/Lvl_MainStreet"), true); } });

	Steps.Add({ 0.8f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		if (Notes->Who == INDEX_NONE)
		{
			return;
		}

		TestFalse(TEXT("Settled, nobody is being taken any more"), Run->Taking.bOn);
		TestTrue(TEXT("Taken, they are the player's, who is an owner now"), Run->Stable.bStarted && Run->Stable.Fighters.Num() == 1 && Run->Stable.Fighters[0].bOwned);
		TestTrue(TEXT("And behind the player, not yet brought to the yard"), Run->Stable.Fighters.Num() == 1 && Run->Stable.Fighters[0].bInTow && Town->GetTowCount() == 1);
		TestTrue(TEXT("With their wrists tied"), Town->GetTowBody(0) && Town->GetTowBody(0)->IsBound());
		TestEqual(TEXT("They are gone from where they stood"), Town->GetMark(Notes->Asked.Mark), 1);
		TestTrue(TEXT("Nobody stands there"), !Town->GetPeople().IsValidIndex(Notes->Who) || !Town->GetPeople()[Notes->Who]);
		TestTrue(*FString::Printf(TEXT("The player is told (%s)"), *Town->GetNotice()), Town->GetNotice().Contains(TEXT("is yours")) && Town->GetNotice().Contains(TEXT("yard")));

		GutTests::Screenshot(TEXT("82_taken_and_in_tow"));

		// Put a stationary person directly on the captive's route, with the player already beyond them.
		const int32 Warden = Find(TEXT("Gate Warden"));
		if (Town->GetTowBody(0) && Town->GetPeople().IsValidIndex(Warden) && Town->GetPeople()[Warden])
		{
			Notes->Start = Town->GetTowBody(0)->GetActorLocation();
			Notes->Blocker = Town->GetPeople()[Warden];
			Notes->Blocker->SetActorLocation(Notes->Start - FVector(170.0, 0.0, 0.0), false, nullptr, ETeleportType::TeleportPhysics);
			StandOn(FVector2D(Notes->Start) - FVector2D(610.0, 45.0), 180.0f);
		}
	}, []() { return IsStreetReady(); } });

	Steps.Add({ 0.0f, [this, Notes]()
	{
		UGutGameInstance* Run = GetRun();
		TestTrue(TEXT("The follower got around the warden"), Notes->Blocker.IsValid() && GetTown()->GetTowBody(0) &&
			GetTown()->GetTowBody(0)->GetActorLocation().X < Notes->Start.X - 240.0);
		TestTrue(TEXT("The warden addresses the captive who bumped them"), Notes->bWarned);
		TestTrue(*FString::Printf(TEXT("The captive skirts the warden (closest %.1f cm)"), Notes->MinimumGap), Notes->MinimumGap >= 58.0);

		// and the other two ways: dead, and got away
		Run->Stable = FGutStableState();
		Run->Story = Notes->Story;

		Run->Taking = Notes->Asked;
		Run->Taking.Outcome = 2;
	}, [Notes]()
	{
		const ATownGameMode* Town = GetTown();
		const AGutFighter* Follower = Town->GetTowBody(0);
		if (!Follower || !Notes->Blocker.IsValid())
		{
			return true;
		}
		const FVector At = Follower->GetActorLocation();
		Notes->MinimumGap = FMath::Min(Notes->MinimumGap, FVector::Dist2D(At, Notes->Blocker->GetActorLocation()));
		const FTownCall* Bark = Town->GetBark();
		Notes->bWarned |= Bark && Bark->Speaker == TEXT("Gate Warden") && Bark->Words.Contains(TEXT("slave"));
		Notes->Followed += Town->GetWorld()->GetDeltaSeconds();
		return At.X < Notes->Start.X - 250.0 || Notes->Followed > 6.0f;
	} });

	Steps.Add({ 0.2f, [this]() { AutomationOpenMap(TEXT("/Game/Town/Lvl_MainStreet"), true); } });

	Steps.Add({ 0.6f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		if (Notes->Who != INDEX_NONE)
		{
			TestTrue(TEXT("Dead, nobody is anybody's"), !Run->Stable.bStarted && Run->Stable.Fighters.IsEmpty() && Town->GetTowCount() == 0);
			TestTrue(*FString::Printf(TEXT("And the player is told so (%s)"), *Town->GetNotice()), Town->GetNotice().Contains(TEXT("dead")));
			TestEqual(TEXT("They are gone from where they stood all the same"), Town->GetMark(Notes->Asked.Mark), 1);
		}

		Run->Story = Notes->Story;
		Run->Stable = Notes->Stable;
		Run->Taking = FGutTaking();
	}, []() { return IsStreetReady(); } });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGutTakingTest, "Ashmarket.Gut.Taking", GutTests::Flags)

bool FGutTakingTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;

	UGutGameInstance* Run = GetRun();

	if (!Run)
	{
		AddError(TEXT("No run to take anybody in"));
		return false;
	}

	Run->Taking = FGutTaking();
	Run->Taking.bOn = true;
	Run->Taking.Mark = FName("took.test");
	Run->Taking.Who.FighterName = FText::FromString(TEXT("Gristle"));
	Run->Taking.Who.Strength = 1;
	Run->Taking.Who.Speed = 1;
	Run->Taking.Who.bOwned = true;

	Run->bAtDoor = false;
	Run->bSandbox = true;
	Run->bStable = false;
	Run->bWindow = false;

	if (!AutomationOpenMap(TEXT("/Game/Gut/Lvl_Alley"), true))
	{
		AddError(TEXT("Could not open the dead end"));
		return false;
	}

	TArray<FScript::FStep> Steps;

	Steps.Add({ 0.3f, [this]()
	{
		const GutTests::FFight Fight = GutTests::GetFight();

		if (!TestTrue(TEXT("The dead end has the cage's rules and two in it"), Fight.IsValid()))
		{
			return;
		}

		TestTrue(TEXT("It is a taking"), Fight.GameMode->IsTaking() && !Fight.GameMode->IsOnLadder());
		TestTrue(TEXT("Nobody has anything in their hands"), !Fight.Player->GetWeapon() && !Fight.Enemy->GetWeapon());
		TestTrue(*FString::Printf(TEXT("Whoever is being taken has the name they were given (%s)"), *Fight.Enemy->GetDisplayName().ToString()), Fight.Enemy->GetDisplayName().ToString() == TEXT("Gristle"));
		TestEqual(TEXT("Nothing is decided"), Fight.GameMode->GetTakingOutcome(), 0);

		GutTests::Screenshot(TEXT("80_the_dead_end"));

		// beaten down past where they give up, and not dead
		Fight.Enemy->SetHealth(Fight.Enemy->GetMaxHealth() * (Fight.GameMode->TakenAtHealth - 0.05f));
	}, []()
	{
		const GutTests::FFight Fight = GutTests::GetFight();

		return Fight.IsValid() && Fight.GameMode->GetPhase() == EGutFightPhase::Fighting;
	} });

	Steps.Add({ 0.4f, [this]()
	{
		const GutTests::FFight Fight = GutTests::GetFight();
		UGutGameInstance* Run = GetRun();

		if (Fight.IsValid())
		{
			TestEqual(TEXT("Beaten down, they are taken"), Fight.GameMode->GetTakingOutcome(), 1);
			TestTrue(TEXT("Alive"), Fight.Enemy->IsAlive());
			TestTrue(TEXT("And it is over"), Fight.GameMode->GetPhase() == EGutFightPhase::PlayerWon);

			GutTests::Screenshot(TEXT("81_beaten_down"));
		}

		// (nobody is walked back to a town from a test)
		Run->Taking = FGutTaking();
		Run->bSandbox = false;
	}, []()
	{
		const GutTests::FFight Fight = GutTests::GetFight();

		return !Fight.IsValid() || Fight.GameMode->GetTakingOutcome() != 0;
	} });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

/**
 *  Ashmarket.Town.TakingThrough  a taking from one end to the other, with nothing held shut: somebody on Main Street is
 *                                gone for, the dead end opens with the two of them in it, they are beaten down, the town
 *                                opens again where the player stood, and they are behind the player with their wrists
 *                                tied. The parts are each tested in Ashmarket.Town.Taking and Ashmarket.Gut.Taking: this
 *                                is the joins between them.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownTakingThroughTest, "Ashmarket.Town.TakingThrough", GutTests::Flags)

bool FTownTakingThroughTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace StoryTests;

	struct FNotes
	{
		FTownStoryState Story;
		FGutStableState Stable;
		FName Mark;
		FVector Stood = FVector::ZeroVector;
		bool bAsked = false;
	};

	TSharedRef<FNotes> Notes = MakeShared<FNotes>();

	if (!AutomationOpenMap(TEXT("/Game/Town/Lvl_MainStreet"), true))
	{
		AddError(TEXT("Could not open Main Street's level"));
		return false;
	}

	TArray<FScript::FStep> Steps;

	Steps.Add({ 0.8f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();
		const UTownPlaceData* Place = Town->GetPlace();

		Notes->Story = Run->Story;
		Notes->Stable = Run->Stable;

		Run->Stable = FGutStableState();
		Run->Taking = FGutTaking();

		const int32 Who = Place->People.IndexOfByPredicate([Town](const FTownPerson& Person)
		{
			// (somebody with no tag, who can be taken hold of: not somebody a mission has given a mark to be fought under,
			// as Sergeant Rook has since 4 December)
			return !Person.Taken.IsNone() && Town->GetMark(Person.Taken) == 0 && Person.Lines.ContainsByPredicate([](const FTownLine& Line)
			{
				return Line.Answers.ContainsByPredicate([](const FTownAnswer& Answer) { return Answer.Deed == ETownDeed::Take; });
			});
		});

		if (!TestTrue(TEXT("Somebody on Main Street has no tag"), Who != INDEX_NONE && Town->GetPeople().IsValidIndex(Who) && Town->GetPeople()[Who]))
		{
			return;
		}

		Notes->Mark = Place->People[Who].Taken;

		const FVector At = Town->GetPeople()[Who]->GetActorLocation();

		StandOn(FVector2D(At.X - 105.0f, At.Y), 0.0f);

		Town->Tick(0.0f);
		Town->Interact();

		Notes->Stood = Town->GetWalker()->GetActorLocation();
		Notes->bAsked = TestTrue(TEXT("Going for them"), Town->IsTalking() && Say(TEXT("Take hold")));
	}, []() { return IsStreetReady(); } });

	// the dead end, with the two of them in it, at the bell
	Steps.Add({ 0.5f, [this, Notes]()
	{
		const GutTests::FFight Fight = GutTests::GetFight();

		if (!Notes->bAsked || !TestTrue(TEXT("The dead end opened with the two of them in it"), Fight.IsValid() && Fight.GameMode->IsTaking()))
		{
			return;
		}

		TestTrue(*FString::Printf(TEXT("It is fought in the dead end (%s)"), *Fight.GameMode->GetWorld()->GetMapName()), Fight.GameMode->GetWorld()->GetMapName().Contains(TEXT("Alley")));
		TestTrue(TEXT("Bare hands on both sides, and no collar on the player"), !Fight.Player->GetWeapon() && !Fight.Enemy->GetWeapon() && !Fight.Player->IsCollared());

		GutTests::Screenshot(TEXT("83_through_the_dead_end"));

		Fight.Enemy->SetHealth(Fight.Enemy->GetMaxHealth() * (Fight.GameMode->TakenAtHealth - 0.05f));
	}, [Notes]()
	{
		const GutTests::FFight Fight = GutTests::GetFight();

		return !Notes->bAsked || (Fight.IsValid() && Fight.GameMode->GetPhase() == EGutFightPhase::Fighting);
	} });

	// its last picture stays up until the player sends it away
	Steps.Add({ 0.3f, [this, Notes]()
	{
		const GutTests::FFight Fight = GutTests::GetFight();

		if (Notes->bAsked && TestTrue(TEXT("Its last picture is still up, however long it is looked at"), Fight.IsValid() && Fight.GameMode->GetTakingOutcome() == 1 && Fight.GameMode->CanRestart()))
		{
			Fight.GameMode->RequestRestart();
		}
	}, [Notes]()
	{
		const GutTests::FFight Fight = GutTests::GetFight();

		// (well past the four seconds it used to stay for)
		return !Notes->bAsked || (Fight.IsValid() && Fight.GameMode->GetTakingOutcome() != 0 && Fight.GameMode->GetPhaseTime() >= 5.0f);
	} });

	// back in the town, when it has been sent away
	Steps.Add({ 1.2f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		if (Notes->bAsked && TestNotNull(TEXT("The town opened again"), Town))
		{
			TestTrue(*FString::Printf(TEXT("It is Main Street the player comes back to (%s)"), *Town->GetPlace()->Name), Town->GetPlace()->Name == TEXT("Main Street"));
			TestTrue(*FString::Printf(TEXT("Where they stood (%.0f cm from it)"), FVector::Dist2D(Town->GetWalker()->GetActorLocation(), Notes->Stood)),
				FVector::Dist2D(Town->GetWalker()->GetActorLocation(), Notes->Stood) < 150.0f);
			TestTrue(TEXT("Whoever was taken is the player's and behind them, wrists tied"), Run->Stable.Fighters.Num() == 1 && Run->Stable.Fighters[0].bInTow && Town->GetTowCount() == 1
				&& Town->GetTowBody(0) && Town->GetTowBody(0)->IsBound());
			TestEqual(TEXT("And gone from where they stood"), Town->GetMark(Notes->Mark), 1);
			TestTrue(*FString::Printf(TEXT("The player is told (%s)"), *Town->GetNotice()), Town->GetNotice().Contains(TEXT("is yours")));
			TestFalse(TEXT("Nobody is being taken any more, and the cage is nobody's"), Run->Taking.bOn || Run->bSandbox);

			GutTests::Screenshot(TEXT("84_through_back_in_the_street"));
		}

		Run->Story = Notes->Story;
		Run->Stable = Notes->Stable;
		Run->Taking = FGutTaking();
	}, [Notes]() { return !Notes->bAsked || IsStreetReady(); } });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

/**
 *  Ashmarket.Town.BeatThrough.*  a fight that a mission asks for, from one end to the other, with nothing held shut and
 *                                nothing told by hand: the answer is said to somebody, the dead end opens with the two of
 *                                them in it, they are beaten down, the place opens again, and the story has heard of it
 *                                by its own rule. One for somebody the town's own list gives (Sergeant Rook, in "The
 *                                badge": from build 16 to build 26 the answer began nothing), one for somebody with no
 *                                tag whom a mission gives (the raider by the road signs: until build 27 the outcome was
 *                                written under another name), and one in each of the two new places that have a fight
 *                                (the Kiln's cistern; Sable in the book room), since coming back to those had never
 *                                been done. Every other test of a fight writes its outcome by hand.
 */
namespace StoryTests
{
	static bool BeatThrough(FAutomationTestBase* Test, const TCHAR* Level, const TCHAR* PlaceName, const TCHAR* Marks, const TCHAR* Who, const TCHAR* Says, const TCHAR* Expected)
	{
		using namespace TownTests;

		struct FNotes
		{
			FTownStoryState Story;
			FGutStableState Stable;
			bool bKept = false;
			bool bAsked = false;
		};

		TSharedRef<FNotes> Notes = MakeShared<FNotes>();

		// who the player is, before the place is opened: who stands in it depends on it
		if (UGutGameInstance* Run = GetRun())
		{
			Notes->Story = Run->Story;
			Notes->Stable = Run->Stable;
			Notes->bKept = true;

			Run->Stable = FGutStableState();
			Run->Taking = FGutTaking();
			Run->Story = FTownStoryState();

			TArray<FString> Terms;
			FString(Marks).ParseIntoArrayWS(Terms);

			for (const FString& Term : Terms)
			{
				if (FString Key, Figure; Term.Split(TEXT("="), &Key, &Figure))
				{
					Run->Story.Marks.Add(FName(*Key), FCString::Atoi(*Figure));
				}
			}
		}

		if (!AutomationOpenMap(Level, true))
		{
			Test->AddError(FString::Printf(TEXT("Could not open %s"), Level));
			return false;
		}

		const FString Place(PlaceName);
		const FString Name(Who);
		const FString Answer(Says);
		const FString Wanted(Expected);

		TArray<FScript::FStep> Steps;

		Steps.Add({ 0.8f, [Test, Notes, Name, Answer]()
		{
			ATownGameMode* Town = GetTown();
			const UTownPlaceData* Data = Town->GetPlace();

			const int32 Index = Data->People.IndexOfByPredicate([&Name, Town](const FTownPerson& Person) { return Person.Name == Name && Town->Holds(Person.When); });

			if (!Test->TestTrue(*FString::Printf(TEXT("%s is there"), *Name), Index != INDEX_NONE && Town->GetPeople().IsValidIndex(Index) && Town->GetPeople()[Index]))
			{
				return;
			}

			Test->TestFalse(*FString::Printf(TEXT("%s has a mark to be fought under"), *Name), Data->People[Index].Taken.IsNone());

			const FVector At = Town->GetPeople()[Index]->GetActorLocation();
			const FVector Front = Town->GetPeople()[Index]->GetActorForwardVector();

			// in front of them, a step off
			StandOn(FVector2D(At.X + Front.X * 105.0f, At.Y + Front.Y * 105.0f), 0.0f);

			Town->Tick(0.0f);
			Town->Interact();

			Notes->bAsked = Test->TestTrue(*FString::Printf(TEXT("\"%s\" is said to %s"), *Answer, *Name), Town->IsTalking() && Say(*Answer));
		}, []() { return IsStreetReady(); } });

		// the dead end, with the two of them in it
		Steps.Add({ 0.5f, [Test, Notes]()
		{
			const GutTests::FFight Fight = GutTests::GetFight();

			if (!Notes->bAsked || !Test->TestTrue(TEXT("The dead end opened with the two of them in it"), Fight.IsValid() && Fight.GameMode->IsTaking()))
			{
				Notes->bAsked = false;
				return;
			}

			Fight.Enemy->SetHealth(Fight.Enemy->GetMaxHealth() * (Fight.GameMode->TakenAtHealth - 0.05f));
		}, [Notes]()
		{
			const GutTests::FFight Fight = GutTests::GetFight();

			return !Notes->bAsked || (Fight.IsValid() && Fight.GameMode->GetPhase() == EGutFightPhase::Fighting);
		} });

		Steps.Add({ 0.3f, [Test, Notes]()
		{
			const GutTests::FFight Fight = GutTests::GetFight();

			if (Notes->bAsked && Test->TestTrue(TEXT("They are beaten, and it can be gone on from"), Fight.IsValid() && Fight.GameMode->GetTakingOutcome() != 0 && Fight.GameMode->CanRestart()))
			{
				Fight.GameMode->RequestRestart();
			}
		}, [Notes]()
		{
			const GutTests::FFight Fight = GutTests::GetFight();

			return !Notes->bAsked || (Fight.IsValid() && Fight.GameMode->GetTakingOutcome() != 0 && Fight.GameMode->GetPhaseTime() >= 5.0f);
		} });

		// back where it was begun, and the story has heard
		Steps.Add({ 1.5f, [Test, Notes, Place, Wanted]()
		{
			ATownGameMode* Town = GetTown();
			UGutGameInstance* Run = GetRun();

			if (Notes->bAsked && Test->TestNotNull(TEXT("The town opened again"), Town) && Town->GetPlace())
			{
				Test->TestTrue(*FString::Printf(TEXT("It is %s the player comes back to (%s)"), *Place, *Town->GetPlace()->Name), Town->GetPlace()->Name == Place);

				TArray<FString> Terms;
				Wanted.ParseIntoArrayWS(Terms);

				for (const FString& Term : Terms)
				{
					Test->TestTrue(*FString::Printf(TEXT("The story has heard, by its own rule: %s"), *Term), Town->Holds(Term));
				}

				Test->TestFalse(TEXT("Nobody is being fought any more, and the cage is nobody's"), Run->Taking.bOn || Run->bSandbox);
			}

			if (Run && Notes->bKept)
			{
				Run->Story = Notes->Story;
				Run->Stable = Notes->Stable;
				Run->Taking = FGutTaking();
			}
		}, [Notes]() { return !Notes->bAsked || IsStreetReady(); } });

		ADD_LATENT_AUTOMATION_COMMAND(FScript(Test, MoveTemp(Steps)));

		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownBeatThroughTest, "Ashmarket.Town.BeatThrough.Rook", GutTests::Flags)

bool FTownBeatThroughTest::RunTest(const FString& Parameters)
{
	return StoryTests::BeatThrough(this, TEXT("/Game/Town/Lvl_MainStreet"), TEXT("Main Street"), TEXT("w5=2"), TEXT("Sergeant Rook"), TEXT("By the Captain's writ"),
		TEXT("rook=1 w5.how=1"));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownBeatThroughSignsTest, "Ashmarket.Town.BeatThrough.RoadSigns", GutTests::Flags)

bool FTownBeatThroughSignsTest::RunTest(const FString& Parameters)
{
	return StoryTests::BeatThrough(this, TEXT("/Game/Town/Lvl_Flats"), TEXT("The Flats"), TEXT("gate.out=1 j5=2"), TEXT("A raider by the road signs"), TEXT("Get off them"),
		TEXT("j5.clear=1"));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownBeatThroughKilnTest, "Ashmarket.Town.BeatThrough.Kiln", GutTests::Flags)

bool FTownBeatThroughKilnTest::RunTest(const FString& Parameters)
{
	return StoryTests::BeatThrough(this, TEXT("/Game/Town/Lvl_Kiln"), TEXT("The Kiln"), TEXT("gate.out=1 j6=2"), TEXT("A raider at the cistern"), TEXT("I am not paying for it"),
		TEXT("j6.clear=1"));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownBeatThroughBookRoomTest, "Ashmarket.Town.BeatThrough.BookRoom", GutTests::Flags)

bool FTownBeatThroughBookRoomTest::RunTest(const FString& Parameters)
{
	return StoryTests::BeatThrough(this, TEXT("/Game/Town/Lvl_BookRoom"), TEXT("The Book Room"), TEXT("burn=4 burn.in=1 burn.draw=1 sable.test=2 sab.side=2"), TEXT("Sable"),
		TEXT("Step back, Sable"), TEXT("took.bsable.out=1|took.bsable.out=2"));
}

/**
 *  Ashmarket.Town.Champion       whoever kills the Champion holds a tenth of the Gut, and goes out to the street by the
 *                                gate: they are not sold into the pool again. The fighters' door has no card for them,
 *                                until the town's story posts one (Mother Ledger's, under Law 4): then it is theirs to
 *                                answer, though the ladder has no fight left. (Until 4 December the cage said "a piece of
 *                                it is yours now", paid nothing, and sent whoever heard it back to the foot of the ladder.)
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownChampionTest, "Ashmarket.Town.Champion", GutTests::Flags)

bool FTownChampionTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace StoryTests;

	struct FNotes
	{
		FTownStoryState Story;
		FGutLadderState Ladder;
		FGutLadderState RungStart;
		FGutStableState Stable;
		TOptional<bool> Forced;
		FName Level;
		bool bLadder = false;
		bool bKept = false;
		bool bOut = false;
		bool bIn = false;
	};

	TSharedRef<FNotes> Notes = MakeShared<FNotes>();

	// somebody who has just won the last fight of the last rank (the Champion's, which is one fight), and was not spared
	if (UGutGameInstance* Run = GetRun())
	{
		Notes->Story = Run->Story;
		Notes->Ladder = Run->Ladder;
		Notes->RungStart = Run->LadderAtRungStart;
		Notes->Stable = Run->Stable;
		Notes->Forced = Run->bStreetForced;
		Notes->bLadder = Run->bLadderStarted;
		Notes->Level = Run->TownLevel;
		Notes->bKept = true;

		// (who has not been out in the town before: the street they go out to is the one the cage stands in)
		Run->TownLevel = NAME_None;

		// (and who is in the cage as a fighter on the ladder, whatever the test before this one left the cage as)
		Run->bSandbox = false;
		Run->bWindow = false;
		Run->bStable = false;
		Run->bAtDoor = false;
		Run->bGoingToStreet = false;

		Run->Story = FTownStoryState();
		Run->Stable = FGutStableState();
		Run->Taking = FGutTaking();
		Run->bLadderStarted = true;
		Run->Ladder = FGutLadderState();
		Run->Ladder.Rank = 3;
		Run->Ladder.Rung = 1;
		Run->Ladder.bFinished = true;
		Run->Ladder.Water = 60.0f;
		Run->LadderAtRungStart = Run->Ladder;
		Run->bStreetForced = true;
	}

	if (!AutomationOpenMap(TEXT("/Game/Gut/Lvl_Gut"), true))
	{
		AddError(TEXT("Could not open the cage's level"));
		return false;
	}

	TArray<FScript::FStep> Steps;

	// the gate, at the top of the ladder
	Steps.Add({ 0.5f, [this, Notes]()
	{
		const GutTests::FFight Fight = GutTests::GetFight();
		UGutGameInstance* Run = GetRun();

		if (!TestTrue(TEXT("The cage opens on the gate"), Fight.IsValid() && Fight.GameMode->GetPhase() == EGutFightPhase::Gate))
		{
			return;
		}

		TestTrue(TEXT("Whoever killed the Champion holds a tenth of the Gut"), Run->IsChampion());
		TestEqual(TEXT("Paid from the day after this"), Run->Story.Marks.FindRef(FName("champion.paid")), Run->GetDay());

		Fight.GameMode->LeaveGate();

		Notes->bOut = true;
	}, []()
	{
		const GutTests::FFight Fight = GutTests::GetFight();

		return Fight.IsValid() && Fight.GameMode->GetPhase() == EGutFightPhase::Gate;
	} });

	// the street
	Steps.Add({ 0.8f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		if (!Notes->bOut || !TestTrue(TEXT("The Champion goes out by the gate, to the street"), Town && Town->GetPlace()))
		{
			Notes->bOut = false;
			return;
		}

		TestEqual(TEXT("To Pool Street"), Town->GetPlace()->Name, FString(TEXT("Pool Street")));
		TestTrue(TEXT("And is not sold into the pool again: still at the top of the ladder, with nothing of it left to fight"), Run->Ladder.Rank == 3 && Run->Ladder.bFinished && Run->IsChampion());
		TestEqual(TEXT("With what they held"), Town->GetMark(FName("water")), 60);

		const UTownPlaceData* Place = Town->GetPlace();
		const int32 Door = Place->Doors.IndexOfByPredicate([](const FTownDoor& One) { return One.Deed == ETownDeed::Fight; });

		if (!TestTrue(TEXT("There is a fighters' door"), Door != INDEX_NONE))
		{
			Notes->bOut = false;
			return;
		}

		TestFalse(TEXT("With no card for the Champion, the fighters' door is not gone in at"), Town->Holds(Place->Doors[Door].When));
		TestEqual(TEXT("No card is posted"), Town->GetMark(FName("card")), 0);

		// the question of the book is put to the Gut under Law 4: Mother Ledger's card is posted
		Town->Apply(TEXT("take=2 take.card=1"));

		TestEqual(TEXT("A card is posted"), Town->GetMark(FName("card")), 1);
		TestTrue(TEXT("And the fighters' door is the Champion's to go in at"), Town->Holds(Place->Doors[Door].When));

		StandOn(FVector2D(Place->Doors[Door].Place.X - 60.0f, Place->Doors[Door].Place.Y), 0.0f);

		Town->Tick(0.0f);

		if (TestEqual(TEXT("It is in reach"), Town->GetDoorInReach(), Door))
		{
			Town->Interact();

			Notes->bIn = true;
		}
	}, [Notes]() { return !Notes->bOut || IsStreetReady(); } });

	// the cage again: the card, and not the gate
	Steps.Add({ 0.5f, [this, Notes]()
	{
		const GutTests::FFight Fight = GutTests::GetFight();

		if (Notes->bIn && TestTrue(TEXT("The cage opens on a card for the Champion"), Fight.IsValid() && Fight.GameMode->GetPhase() == EGutFightPhase::Card))
		{
			TestTrue(TEXT("It is the card the town's story posted"), Fight.GameMode->IsStoryFight());
			TestEqual(TEXT("Mother Ledger's"), Fight.GameMode->GetStoryCard().Whose, FString(TEXT("Mother Ledger")));
		}
	}, [Notes]()
	{
		const GutTests::FFight Fight = GutTests::GetFight();

		return !Notes->bIn || (Fight.IsValid() && (Fight.GameMode->GetPhase() == EGutFightPhase::Card || Fight.GameMode->GetPhase() == EGutFightPhase::Gate));
	} });

	// (the card as the Champion sees it, when pictures are being taken)
	Steps.Add({ 1.2f, [Notes]()
	{
		if (Notes->bIn)
		{
			GutTests::Screenshot(TEXT("champion_card_law_4"));
		}
	} });

	Steps.Add({ 0.6f, [Notes]()
	{
		// everything as it was
		if (UGutGameInstance* Run = GetRun(); Run && Notes->bKept)
		{
			Run->Story = Notes->Story;
			Run->Ladder = Notes->Ladder;
			Run->LadderAtRungStart = Notes->RungStart;
			Run->Stable = Notes->Stable;
			Run->bStreetForced = Notes->Forced;
			Run->bLadderStarted = Notes->bLadder;
			Run->TownLevel = Notes->Level;
		}
	} });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

/**
 *  Ashmarket.Town.Sleep          somebody who keeps nobody sleeps in the cells by the fighters' door on Pool Street, and
 *                                it is tomorrow: a night is a day, a day's thirst and a day's hunger, and a day's mending
 *                                of whatever hurt they carry, night by night. (Until 4 December nobody without a yard
 *                                had a tomorrow at all.)
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownSleepTest, "Ashmarket.Town.Sleep", GutTests::Flags)

bool FTownSleepTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace StoryTests;

	if (!AutomationOpenMap(TEXT("/Game/Town/Lvl_PoolStreet"), true))
	{
		AddError(TEXT("Could not open Pool Street's level"));
		return false;
	}

	TArray<FScript::FStep> Steps;

	Steps.Add({ 0.8f, [this]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();
		const UTownPlaceData* Place = Town->GetPlace();

		const FTownStoryState StoryWas = Run->Story;
		const FGutStableState StableWas = Run->Stable;
		const FGutNeeds NeedsWas = Run->Needs;
		const int32 SeenWas = Run->DaySeen;
		const bool bClockWas = Town->bNeedsClock;

		Run->Story = FTownStoryState();
		Run->Stable = FGutStableState();
		Run->Needs = FGutNeeds();
		Run->Needs.Add(0.0f, 0.0f, 60.0f);

		Town->bNeedsClock = true;

		const int32 Door = Place->Doors.IndexOfByPredicate([](const FTownDoor& One) { return One.Deed == ETownDeed::Rest; });

		if (TestTrue(TEXT("There is somewhere on Pool Street to sleep"), Door != INDEX_NONE))
		{
			const int32 DayWas = Run->GetDay();

			StandOn(FVector2D(Place->Doors[Door].Place.X - 60.0f, Place->Doors[Door].Place.Y), 0.0f);

			Town->Tick(0.0f);

			if (TestEqual(TEXT("It is in reach of somebody who keeps nobody"), Town->GetDoorInReach(), Door))
			{
				Town->Interact();

				TestEqual(TEXT("A night is a day"), Run->GetDay(), DayWas + 1);
				TestTrue(*FString::Printf(TEXT("And a day's thirst (%.1f) and hunger (%.1f)"), Run->Needs.Thirst, Run->Needs.Hunger),
					FMath::IsNearlyEqual(Run->Needs.Thirst, 12.5f, 1.0f) && FMath::IsNearlyEqual(Run->Needs.Hunger, 17.5f, 1.0f));
				TestTrue(*FString::Printf(TEXT("And a day's mending (a hurt of 60 is %.1f)"), Run->Needs.Hurt), FMath::IsNearlyEqual(Run->Needs.Hurt, 35.0f, 1.0f));
				TestTrue(*FString::Printf(TEXT("The player is told (%s)"), *Town->GetNotice()), Town->GetNotice().Contains(TEXT("You sleep")));

				// and the next night is another
				Town->Tick(0.0f);
				Town->Interact();

				TestEqual(TEXT("Two nights are two days"), Run->GetDay(), DayWas + 2);
				TestTrue(*FString::Printf(TEXT("And two days' thirst (%.1f)"), Run->Needs.Thirst), FMath::IsNearlyEqual(Run->Needs.Thirst, 25.0f, 1.5f));
			}
		}

		Town->bNeedsClock = bClockWas;

		Run->Story = StoryWas;
		Run->Stable = StableWas;
		Run->Needs = NeedsWas;
		Run->DaySeen = SeenWas;
	}, []() { return IsStreetReady(); } });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

/**
 *  Ashmarket.Town.SellAtBlock  somebody the player owns and has behind them is sold at the clerk's table on Block Square:
 *                              the answer is there only while somebody is in tow to sell, the table lists them with what
 *                              the Block gives, and sold they are gone from behind the player and out of the stable.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownSellAtBlockTest, "Ashmarket.Town.SellAtBlock", GutTests::Flags)

bool FTownSellAtBlockTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace StoryTests;

	struct FNotes
	{
		FGutStableState Stable;
		FTownStoryState Story;
	};

	TSharedRef<FNotes> Notes = MakeShared<FNotes>();

	// an owner with one taken person behind them, before the square is opened, which stands them there
	if (UGutGameInstance* Run = GetRun())
	{
		Notes->Stable = Run->Stable;
		Notes->Story = Run->Story;

		Run->Stable = FGutStableState();
		Run->Stable.bStarted = true;
		Run->Stable.Water = 5.0f;

		FGutStableFighter Taken;
		Taken.FighterName = FText::FromString(TEXT("Nettle"));
		Taken.Strength = 2;
		Taken.Speed = 1;
		Taken.bOwned = true;
		Taken.bInTow = true;
		Taken.Price = 40.0f;

		Run->Stable.Fighters.Add(Taken);
		Run->Taking = FGutTaking();
	}

	if (!AutomationOpenMap(TEXT("/Game/Town/Lvl_BlockSquare"), true))
	{
		AddError(TEXT("Could not open Block Square's level"));
		return false;
	}

	TArray<FScript::FStep> Steps;

	Steps.Add({ 1.0f, [this]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();
		const UTownPlaceData* Place = Town->GetPlace();

		TestEqual(TEXT("Somebody is behind the player, and theirs to sell"), Town->GetTowToSell(), 1);

		const int32 Clerk = Find(TEXT("Margin"));

		if (!TestTrue(TEXT("The clerk is at her table"), Clerk != INDEX_NONE))
		{
			return;
		}

		const FTownPerson& Margin = Place->People[Clerk];
		const FVector Before = Margin.Place + (FRotator(0.0f, Margin.Facing, 0.0f).Vector() * 115.0f);

		StandOn(FVector2D(Before.X, Before.Y), Margin.Facing + 180.0f);

		Town->Tick(0.0f);

		TestEqual(TEXT("The clerk is in reach"), Town->GetPersonInReach(), Clerk);

		Town->Interact();

		TestTrue(*FString::Printf(TEXT("With somebody in tow, selling is one of the things to say (%d answers)"), Town->GetAnswers().Num()),
			Town->GetAnswers().ContainsByPredicate([](const FString& Answer) { return Answer.Contains(TEXT("somebody to sell")); }));
		TestTrue(TEXT("Saying it"), Say(TEXT("somebody to sell")));
		TestTrue(TEXT("Opens the table, and not the book"), Town->IsShopping() && Town->IsAtYardPage() && !Town->IsAtBook());

		const TArray<FTownShopLine> Lines = Town->GetShopLines();

		TestTrue(*FString::Printf(TEXT("Whoever is in tow is on it, with what the Block gives (%s, %s)"), Lines.IsEmpty() ? TEXT("") : *Lines[0].Name, Lines.IsEmpty() ? TEXT("") : *Lines[0].PriceText),
			Lines.Num() == 1 && Lines[0].Name.Contains(TEXT("Nettle")) && Lines[0].PriceText == TEXT("+32 L") && Lines[0].bCanBuy);

		GutTests::Screenshot(TEXT("85_somebody_to_sell"));

		Town->HandleMenuInput(EGutMenuInput::Confirm);

		TestTrue(TEXT("Sold, they are out of the stable"), Run->Stable.Fighters.IsEmpty());
		TestEqual(TEXT("And the water is the player's, the Chainmen's fifth taken"), Run->Stable.Water, 37.0f);
		TestEqual(TEXT("Nobody is behind the player"), Town->GetTowCount(), 0);
		TestTrue(*FString::Printf(TEXT("It is said (%s)"), *Town->GetShopSaid()), Town->GetShopSaid().Contains(TEXT("Nettle")) && Town->GetShopSaid().Contains(TEXT("32 L")));
		TestTrue(TEXT("And there is nobody left to sell"), Town->GetShopLines().IsEmpty());

		Town->HandleBack();
	}, []() { return IsStreetReady(); } });

	Steps.Add({ 0.4f, [this, Notes]()
	{
		ATownGameMode* Town = GetTown();

		const int32 Clerk = Find(TEXT("Margin"));

		Town->Tick(0.0f);

		if (Town->GetPersonInReach() == Clerk)
		{
			Town->Interact();

			TestFalse(TEXT("With nobody in tow, there is nothing to say about selling"),
				Town->GetAnswers().ContainsByPredicate([](const FString& Answer) { return Answer.Contains(TEXT("somebody to sell")); }));

			Town->HandleBack();
		}

		GetRun()->Stable = Notes->Stable;
		GetRun()->Story = Notes->Story;
	} });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

/**
 *  Ashmarket.Town.SmallPrint  the Chainmen's first piece of work: taken from Harrow at the Block; Finch's slip covered out
 *                             of the player's own water on Main Street; Ansah's paid by the Guildmaster in the Scrappers'
 *                             yard; Krait gone for at the Last Call, taken, and handed to Harrow, who then pays for the
 *                             three. What is asked of a taken person ("held.", "hand:", ".out") is tested here.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownSmallPrintTest, "Ashmarket.Town.SmallPrint", GutTests::Flags)

bool FTownSmallPrintTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace StoryTests;

	struct FWas
	{
		FKept Kept;
		FGutStableState Stable;
	};

	TSharedRef<FWas> Was = MakeShared<FWas>();

	if (!AutomationOpenMap(TEXT("/Game/Town/Lvl_BlockSquare"), true))
	{
		AddError(TEXT("Could not open Block Square's level"));
		return false;
	}

	const auto StandWith = [](const TCHAR* Name, const FVector2D& Off)
	{
		const ATownGameMode* Town = GetTown();
		const int32 Who = Find(Name);

		if (Who != INDEX_NONE)
		{
			const FVector Theirs = Town->GetPlace()->People[Who].Place;

			StandOn(FVector2D(Theirs.X + Off.X, Theirs.Y + Off.Y), FVector(-Off.X, -Off.Y, 0.0f).Rotation().Yaw);
		}
	};

	const auto Ask = [this](const TCHAR* Of, const TCHAR* Hears, const TCHAR* Says)
	{
		ATownGameMode* Town = GetTown();

		Town->Tick(0.0f);

		TestEqual(*FString::Printf(TEXT("%s is in reach"), Of), Town->GetPersonInReach(), Find(Of));

		Town->Interact();

		TestTrue(*FString::Printf(TEXT("%s says the thing (%s)"), Of, *Town->GetWords()), Town->GetWords().Contains(Hears));
		TestTrue(*FString::Printf(TEXT("%s can be told \"%s\""), Of, Says), Say(Says));

		for (int32 i = 0; i < 4 && Town->IsTalking(); ++i)
		{
			Town->Interact();
		}

		if (Town->IsTalking())
		{
			Town->HandleBack();
		}
	};

	const auto In = [](const TCHAR* Place) { return [Place]() { return IsStreetReady() && GetTown()->GetPlace() && GetTown()->GetPlace()->Name == Place; }; };

	TArray<FScript::FStep> Steps;

	Steps.Add({ 0.8f, [this, Was, StandWith]()
	{
		UGutGameInstance* Run = GetRun();

		Was->Kept.bLadder = Run->bLadderStarted;
		Was->Kept.Ladder = Run->Ladder;
		Was->Kept.RungStart = Run->LadderAtRungStart;
		Was->Kept.Story = Run->Story;
		Was->Kept.Bag = Run->Bag;
		Was->Stable = Run->Stable;

		Run->bStreetForced = true;
		Run->Story = FTownStoryState();
		Run->Stable = FGutStableState();
		Run->Taking = FGutTaking();
		Run->bLadderStarted = true;
		Run->Ladder.Water = 30.0f;

		TestTrue(TEXT("Harrow is at the Block"), Find(TEXT("Harrow")) != INDEX_NONE && GetTown()->GetPeople()[Find(TEXT("Harrow"))] != nullptr);

		StandWith(TEXT("Harrow"), FVector2D(0.0f, -110.0f));
	}, In(TEXT("Block Square")) });

	Steps.Add({ 0.6f, [this, Ask]()
	{
		ATownGameMode* Town = GetTown();

		Ask(TEXT("Harrow"), TEXT("three slips overdue"), TEXT("I will close them"));

		TestEqual(TEXT("The work is taken"), Town->GetMark(FName("c1")), 2);

		TArray<const FTownMission*> Work;
		Town->GetWorkInHand(Work);

		if (TestTrue(TEXT("And is the work in hand"), Work.Num() == 1 && Work[0]->Key == FName("c1")))
		{
			TArray<FString> Things;
			TArray<bool> Done;

			Town->GetMissionTally(*Work[0], Things, Done);

			TestTrue(TEXT("With four things to it, none done"), Things.Num() == 4 && !Done.Contains(true));
		}

		AutomationOpenMap(TEXT("/Game/Town/Lvl_MainStreet"), true);
	} });

	Steps.Add({ 0.8f, [this, StandWith]()
	{
		TestTrue(TEXT("Odalys Finch is at her grill on Main Street"), Find(TEXT("Odalys Finch")) != INDEX_NONE && GetTown()->GetPeople()[Find(TEXT("Odalys Finch"))] != nullptr);
		TestTrue(TEXT("And there is something to dig for under her cart"), GetTown()->GetPlace()->Doors.ContainsByPredicate([](const FTownDoor& Door) { return Door.Prompt.Contains(TEXT("Dig under")); }));

		StandWith(TEXT("Odalys Finch"), FVector2D(0.0f, -110.0f));
	}, In(TEXT("Main Street")) });

	Steps.Add({ 0.6f, [this, Ask]()
	{
		ATownGameMode* Town = GetTown();

		const int32 Trusted = Town->GetMark(FName("trust"));

		Ask(TEXT("Odalys Finch"), TEXT("Fourteen"), TEXT("I will cover it"));

		TestTrue(TEXT("Covered, her slip is closed out of the player's water, who is the more trusted"), Town->GetMark(FName("slip.f")) == 2 && Town->GetMark(FName("water")) == 16 && Town->GetMark(FName("trust")) == Trusted + 1);

		AutomationOpenMap(TEXT("/Game/Town/Lvl_ScrappersYard"), true);
	} });

	Steps.Add({ 0.8f, [this, StandWith]()
	{
		TestTrue(TEXT("Lamp Ansah is in the Scrappers' yard"), Find(TEXT("Lamp Ansah")) != INDEX_NONE && GetTown()->GetPeople()[Find(TEXT("Lamp Ansah"))] != nullptr);

		StandWith(TEXT("Guildmaster Okafor-Reyes"), FVector2D(-115.0f, 0.0f));
	}, In(TEXT("The Scrappers' Yard")) });

	Steps.Add({ 0.6f, [this, Ask]()
	{
		ATownGameMode* Town = GetTown();

		Ask(TEXT("Guildmaster Okafor-Reyes"), TEXT("Harrow's nine"), TEXT("Nine litres"));

		TestTrue(TEXT("The Guildmaster pays Ansah's nine, and the player holds what they held"), Town->GetMark(FName("slip.a")) == 1 && Town->GetMark(FName("water")) == 16);

		AutomationOpenMap(TEXT("/Game/Town/Lvl_LastCall"), true);
	} });

	Steps.Add({ 0.8f, [this, StandWith]()
	{
		TestTrue(TEXT("Benno Krait is at the Last Call"), Find(TEXT("Benno Krait")) != INDEX_NONE && GetTown()->GetPeople()[Find(TEXT("Benno Krait"))] != nullptr);

		GetTown()->bWaysHeld = true;

		StandWith(TEXT("Benno Krait"), FVector2D(-80.0f, -80.0f));
	}, In(TEXT("The Last Call")) });

	Steps.Add({ 0.6f, [this, Ask]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		Ask(TEXT("Benno Krait"), TEXT("Twenty-two"), TEXT("coming with me"));

		TestTrue(*FString::Printf(TEXT("Krait is gone for, under his own name (%s) and his own mark (%s)"), *Run->Taking.Who.FighterName.ToString(), *Run->Taking.Who.TakenAs.ToString()),
			Run->Taking.bOn && Run->Taking.Who.FighterName.ToString() == TEXT("Benno Krait") && Run->Taking.Who.TakenAs == FName("took.krait"));

		// beaten down and taken (the fight is Ashmarket.Gut.Taking's): settled as the Block opens
		Run->Taking.Outcome = 1;
		Run->bSandbox = false;

		AutomationOpenMap(TEXT("/Game/Town/Lvl_BlockSquare"), true);
	} });

	Steps.Add({ 0.8f, [this, StandWith]()
	{
		ATownGameMode* Town = GetTown();

		TestTrue(TEXT("Krait is behind the player, and known to be held under his mark"), Town->GetTowCount() == 1 && Town->GetMark(FName("held.took.krait")) == 1 && Town->GetMark(FName("took.krait.out")) == 1);

		StandWith(TEXT("Harrow"), FVector2D(0.0f, -110.0f));
	}, In(TEXT("Block Square")) });

	Steps.Add({ 0.6f, [this, Ask, StandWith]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		Ask(TEXT("Harrow"), TEXT("closed slips"), TEXT("I have brought Krait in"));

		TestEqual(TEXT("Handed over, his slip is closed as brought in"), Town->GetMark(FName("slip.k")), 3);
		TestTrue(TEXT("And he is nobody's of the player's any more"), Run->Stable.Fighters.IsEmpty() && Town->GetTowCount() == 0 && Town->GetMark(FName("held.took.krait")) == 0);

		GutTests::Screenshot(TEXT("86_harrow_three_closed"));

		StandWith(TEXT("Harrow"), FVector2D(0.0f, -110.0f));
	} });

	Steps.Add({ 0.6f, [this, Ask, Was]()
	{
		ATownGameMode* Town = GetTown();
		UGutGameInstance* Run = GetRun();

		Ask(TEXT("Harrow"), TEXT("three closed"), TEXT("Thirty litres"));

		TestEqual(TEXT("All three closed, the work is done"), Town->GetMark(FName("c1")), 100);
		TestEqual(TEXT("And paid: thirty on the sixteen"), Town->GetMark(FName("water")), 46);
		TestTrue(*FString::Printf(TEXT("The Chainmen think the better of it (%d)"), Town->GetMark(FName("st.chainmen"))), Town->GetMark(FName("st.chainmen")) >= 10);

		Run->bLadderStarted = Was->Kept.bLadder;
		Run->Ladder = Was->Kept.Ladder;
		Run->LadderAtRungStart = Was->Kept.RungStart;
		Run->Story = Was->Kept.Story;
		Run->Bag = Was->Kept.Bag;
		Run->Stable = Was->Stable;
		Run->Taking = FGutTaking();
		Run->bStreetForced = false;
	} });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));

	return true;
}

// Ashmarket: the town outside the cage.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Dom/JsonObject.h"
#include "GameFramework/Controller.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Tests/TownTestHelpers.h"
#include "Town/TownTypes.h"

/**
 *  Ashmarket.Town.Told   every piece of work played through as it is written down, one test to each list in
 *                        Tools/missions/told/. A list is who the player is (water, marks) and steps: a place opened, somebody
 *                        talked to and told things by the words on the answers, a door used, a fight's ending, a lot
 *                        put up and bid for, and what the town's marks must then be. So a piece of work written as
 *                        words in a list (Tools/missions/) is tested by words in a list, with no code of its own.
 *
 *      {"about": "...", "water": 40, "marks": "c1=100 st.chainmen=10", "owner": false, "purse": false, "steps": [
 *        {"place": "Block Square"},
 *        {"talk": "Harrow", "hears": "three slips", "say": ["I will close them"]},      "when": "c1" picks among namesakes; "off": [x, y] cm
 *        {"expect": "c1=2 water>=10"},  {"here": "Weir"},  {"gone": "Weir"},
 *        {"door": "Dig under"},  {"told": "fourteen litres"},
 *        {"set": "day=3"},  {"thrown": 1},  {"asks": "Doc Stitch", "for": "Splint", "litres": 3},
 *        {"ending": "walk", "shows": ["Walked away"], "hides": ["THE YARD"]},
 *        {"outcome": 1},                      the fight just begun ends so (1 down, 2 dead, 3 the player down): then a "place"
 *        {"put_up": "calloway"}, {"bid": 3}, {"hammer": true},
 *        {"wait": 9},                         so many seconds of the game's time (a dark screen with words on it)
 *        {"shot": "c3_guild_pays"}
 *      ]}
 *
 *  The player is stood beside whoever is talked to: that everybody can be WALKED to is Ashmarket.Town.Reach's to say.
 */
IMPLEMENT_COMPLEX_AUTOMATION_TEST(FTownToldTest, "Ashmarket.Town.Told", GutTests::Flags)

namespace ToldTests
{
	static FString Folder()
	{
		return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Tools/missions/told"));
	}

	/** The level of a place by the name its list gives it: every place's data is beside its level */
	static FString FindLevel(const FString& Place)
	{
		TArray<FString> Found;
		IFileManager::Get().FindFiles(Found, *(FPaths::ProjectContentDir() / TEXT("Town/DA_Town_*.uasset")), true, false);

		for (const FString& File : Found)
		{
			const FString Name = FPaths::GetBaseFilename(File);
			const UTownPlaceData* Data = LoadObject<UTownPlaceData>(nullptr, *FString::Printf(TEXT("/Game/Town/%s.%s"), *Name, *Name));

			if (Data && Data->Name == Place)
			{
				return FString::Printf(TEXT("/Game/Town/Lvl_%s"), *Name.RightChop(8));
			}
		}

		return FString();
	}

	static int32 Find(const FString& Name, const FString& When)
	{
		const ATownGameMode* Town = TownTests::GetTown();

		return (Town && Town->GetPlace()) ? Town->GetPlace()->People.IndexOfByPredicate([&](const FTownPerson& Person) { return Person.Name == Name && Person.When.Contains(When); }) : INDEX_NONE;
	}

	static void StandOn(const FVector2D& Where, float Yaw)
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

	static bool Say(const FString& Words)
	{
		ATownGameMode* Town = TownTests::GetTown();
		const TArray<FString> Answers = Town->GetAnswers();
		const int32 Which = Answers.IndexOfByPredicate([&Words](const FString& Answer) { return Answer.Contains(Words); });

		if (Which == INDEX_NONE)
		{
			return false;
		}

		for (int32 i = 0; i < 40 && Town->GetTalkChoice() != Which; ++i)
		{
			Town->HandleMenuInput(EGutMenuInput::Down);
		}

		Town->HandleMenuInput(EGutMenuInput::Confirm);

		return true;
	}

	/** The run as it was found, put back when the list has been played, however it went */
	struct FWas
	{
		bool bLadder = false;
		FGutLadderState Ladder;
		FGutLadderState RungStart;
		FTownStoryState Story;
		TArray<FGutBagItem> Bag;
		FGutStableState Stable;
		FGutNeeds Needs;
		TOptional<bool> Forced;
		bool bKept = false;

		// with one purse (-GutToldOnePurse): the gambler's own water, and whether the tests shared water before
		FGutWindowState Window;
		bool bShared = false;
		bool bOnePurse = false;
	};

	/**
	 *  -GutToldOnePurse plays every list with ONE purse, as the game itself is played since 21 November. The tests are
	 *  run with three (UGutGameInstance::ShareWater does nothing under them unless it is asked to), which is how somebody
	 *  with 300 L came to be read at the Block as holding 70 (the audit of 30 November, A). Run the lists both ways:
	 *      GUT_ARGS=-GutToldOnePurse GUT_TESTS=Ashmarket.Town.Told Tools/run_gut_tests.sh
	 */
	static bool IsOnePurse()
	{
		static const bool bAsked = FParse::Param(FCommandLine::Get(), TEXT("GutToldOnePurse"));

		return bAsked;
	}

	class FPutBack : public IAutomationLatentCommand
	{
	public:

		explicit FPutBack(TSharedRef<FWas> InWas) : Was(InWas) {}

		virtual bool Update() override
		{
			UGutGameInstance* Run = TownTests::GetRun();

			if (Run && Was->bKept)
			{
				Run->bLadderStarted = Was->bLadder;
				Run->Ladder = Was->Ladder;
				Run->LadderAtRungStart = Was->RungStart;
				Run->Story = Was->Story;
				Run->Bag = Was->Bag;
				Run->Stable = Was->Stable;
				Run->Needs = Was->Needs;
				Run->Taking = FGutTaking();
				Run->bStreetForced = Was->Forced;

				if (Was->bOnePurse)
				{
					Run->Window = Was->Window;
					Run->bSharesWaterInTests = Was->bShared;
					Run->ForgetPurse();
				}
			}

			if (ATownGameMode* Town = TownTests::GetTown())
			{
				Town->bWaysHeld = false;
				Town->Thrown.Reset();
			}

			return true;
		}

	private:

		TSharedRef<FWas> Was;
	};
}

void FTownToldTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	TArray<FString> Found;
	IFileManager::Get().FindFiles(Found, *(ToldTests::Folder() / TEXT("*.json")), true, false);
	Found.Sort();

	for (const FString& File : Found)
	{
		OutBeautifiedNames.Add(FPaths::GetBaseFilename(File));
		OutTestCommands.Add(File);
	}
}

bool FTownToldTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace ToldTests;

	FString Text;
	TSharedPtr<FJsonObject> List;

	if (!FFileHelper::LoadFileToString(Text, *(Folder() / Parameters)) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), List) || !List.IsValid())
	{
		AddError(FString::Printf(TEXT("%s could not be read as a list"), *Parameters));
		return false;
	}

	const TArray<TSharedPtr<FJsonValue>>* Listed = nullptr;

	if (!List->TryGetArrayField(TEXT("steps"), Listed) || Listed->IsEmpty() || !(*Listed)[0]->AsObject()->HasField(TEXT("place")))
	{
		AddError(FString::Printf(TEXT("%s has no steps, or does not begin by opening a place"), *Parameters));
		return false;
	}

	TSharedRef<FWas> Was = MakeShared<FWas>();

	// who the player is, before the first place is opened: who stands in it depends on it
	UGutGameInstance* Run = GetRun();

	if (!Run)
	{
		AddError(TEXT("There is no game to play it in"));
		return false;
	}

	Was->bLadder = Run->bLadderStarted;
	Was->Ladder = Run->Ladder;
	Was->RungStart = Run->LadderAtRungStart;
	Was->Story = Run->Story;
	Was->Bag = Run->Bag;
	Was->Stable = Run->Stable;
	Was->Needs = Run->Needs;
	Was->Forced = Run->bStreetForced;
	Was->bKept = true;

	Run->bStreetForced = true;
	Run->Story = FTownStoryState();
	Run->Stable = FGutStableState();
	Run->Taking = FGutTaking();
	Run->Bag.Reset();
	Run->Needs = FGutNeeds();

	const float Water = static_cast<float>(List->HasField(TEXT("water")) ? List->GetNumberField(TEXT("water")) : 40.0);

	if (List->HasField(TEXT("owner")) && List->GetBoolField(TEXT("owner")))
	{
		Run->bLadderStarted = false;
		Run->Stable.bStarted = true;
		Run->Stable.Water = Water;
	}
	else
	{
		Run->bLadderStarted = true;
		Run->Ladder.Water = Water;
	}

	// one purse, holding what the list says the player holds and nothing else: for every list when it is asked for on
	// the command line, and for a list that says "purse": true whenever it is run (somebody with no yard holds only the
	// yard's stake at the Block with three purses, and cannot be made to buy there)
	if (ToldTests::IsOnePurse() || (List->HasField(TEXT("purse")) && List->GetBoolField(TEXT("purse"))))
	{
		Was->Window = Run->Window;
		Was->bShared = Run->bSharesWaterInTests;
		Was->bOnePurse = true;

		Run->Window = FGutWindowState();
		Run->ForgetPurse();
		Run->bSharesWaterInTests = true;
		Run->ShareWater();
	}

	const auto SetMarks = [](UGutGameInstance* Into, const FString& Marks)
	{
		TArray<FString> Terms;
		Marks.ParseIntoArrayWS(Terms);

		for (const FString& Term : Terms)
		{
			FString Key, Figure;

			if (Term.Split(TEXT("="), &Key, &Figure))
			{
				Into->Story.Marks.Add(FName(*Key), FCString::Atoi(*Figure));
			}
		}
	};

	SetMarks(Run, List->HasField(TEXT("marks")) ? List->GetStringField(TEXT("marks")) : FString());

	TArray<FScript::FStep> Steps;

	// the place the steps that follow are in: each waits for it to be open with everybody stood
	TSharedRef<FString> Expected = MakeShared<FString>();

	for (int32 Index = 0; Index < Listed->Num(); ++Index)
	{
		const TSharedPtr<FJsonObject> Step = (*Listed)[Index]->AsObject();

		if (!Step.IsValid())
		{
			continue;
		}

		const FString Where = FString::Printf(TEXT("%s, step %d"), *FPaths::GetBaseFilename(Parameters), Index + 1);
		const FString In = *Expected;
		const auto Ready = [In]() { return In.IsEmpty() || (IsStreetReady() && GetTown()->GetPlace() && GetTown()->GetPlace()->Name == In); };

		if (Step->HasField(TEXT("place")))
		{
			const FString Place = Step->GetStringField(TEXT("place"));
			const FString Level = FindLevel(Place);

			if (Level.IsEmpty())
			{
				AddError(FString::Printf(TEXT("%s: there is no place called %s"), *Where, *Place));
				break;
			}

			Steps.Add({ Index == 0 ? 0.0f : 0.3f, [this, Level, Where]()
			{
				if (!AutomationOpenMap(Level, true))
				{
					AddError(FString::Printf(TEXT("%s: %s could not be opened"), *Where, *Level));
				}
			}, Ready });

			*Expected = Place;

			// and the ways out of it are held shut: a fight begun is ended by the list, a way gone through is a "place"
			Steps.Add({ 0.8f, []() { GetTown()->bWaysHeld = true; }, [Place]() { return IsStreetReady() && GetTown()->GetPlace() && GetTown()->GetPlace()->Name == Place; } });

			continue;
		}

		if (Step->HasField(TEXT("wait")))
		{
			// so many seconds of the game's own time: a dark screen is read out, somebody walks somewhere
			Steps.Add({ static_cast<float>(Step->GetNumberField(TEXT("wait"))), []() {}, Ready });

			continue;
		}

		if (Step->HasField(TEXT("talk")))
		{
			const FString Name = Step->GetStringField(TEXT("talk"));
			const FString When = Step->HasField(TEXT("when")) ? Step->GetStringField(TEXT("when")) : FString();
			const FString Hears = Step->HasField(TEXT("hears")) ? Step->GetStringField(TEXT("hears")) : FString();

			TArray<FString> Says;

			if (const TArray<TSharedPtr<FJsonValue>>* Said = nullptr; Step->TryGetArrayField(TEXT("say"), Said))
			{
				for (const TSharedPtr<FJsonValue>& One : *Said)
				{
					Says.Add(One->AsString());
				}
			}

			FVector2D Off = FVector2D::ZeroVector;
			bool bOff = false;

			if (const TArray<TSharedPtr<FJsonValue>>* Given = nullptr; Step->TryGetArrayField(TEXT("off"), Given) && Given->Num() == 2)
			{
				Off = FVector2D((*Given)[0]->AsNumber(), (*Given)[1]->AsNumber());
				bOff = true;
			}

			Steps.Add({ 0.3f, [this, Name, When, Where, Off, bOff]()
			{
				const ATownGameMode* Town = GetTown();
				const int32 Who = Find(Name, When);

				if (Who == INDEX_NONE || !Town->GetPeople().IsValidIndex(Who) || !Town->GetPeople()[Who])
				{
					AddError(FString::Printf(TEXT("%s: %s is not here to be talked to"), *Where, *Name));
					return;
				}

				// before them, where they look; or where the list says, for somebody behind a counter
				const FTownPerson& Person = Town->GetPlace()->People[Who];
				const FVector Theirs = Town->GetPeople()[Who]->GetActorLocation();
				const FVector2D From = bOff ? Off : FVector2D(FRotator(0.0f, Person.Facing, 0.0f).Vector() * 115.0f);

				StandOn(FVector2D(Theirs.X + From.X, Theirs.Y + From.Y), FVector(-From.X, -From.Y, 0.0f).Rotation().Yaw);
			}, Ready });

			Steps.Add({ 0.5f, [this, Name, When, Hears, Says, Where]()
			{
				ATownGameMode* Town = GetTown();
				const int32 Who = Find(Name, When);

				if (Who == INDEX_NONE)
				{
					return;
				}

				Town->Tick(0.0f);

				if (Town->GetPersonInReach() != Who)
				{
					AddError(FString::Printf(TEXT("%s: %s is not in reach (%d is)"), *Where, *Name, Town->GetPersonInReach()));
					return;
				}

				Town->Interact();

				if (!Hears.IsEmpty() && !Town->GetWords().Contains(Hears))
				{
					AddError(FString::Printf(TEXT("%s: %s was to say \"%s\" and says \"%s\""), *Where, *Name, *Hears, *Town->GetWords()));
				}

				for (const FString& Words : Says)
				{
					bool bSaid = false;

					for (int32 i = 0; i < 8 && Town->IsTalking() && !bSaid; ++i)
					{
						bSaid = Say(Words);

						if (!bSaid)
						{
							// not one of the answers yet: on to whatever they say next
							if (!Town->GetAnswers().IsEmpty())
							{
								break;
							}

							Town->Interact();
						}
					}

					if (!bSaid)
					{
						AddError(FString::Printf(TEXT("%s: %s cannot be told \"%s\". They say \"%s\", and can be told: %s"), *Where, *Name, *Words, *Town->GetWords(), *FString::Join(Town->GetAnswers(), TEXT(" | "))));
						break;
					}
				}

				// heard out, and left
				for (int32 i = 0; i < 6 && Town->IsTalking() && Town->GetAnswers().IsEmpty(); ++i)
				{
					Town->Interact();
				}

				if (Town->IsTalking())
				{
					Town->HandleBack();
				}

				if (Town->IsTalking())
				{
					Town->HandleBack();
				}
			} });

			continue;
		}

		if (Step->HasField(TEXT("door")))
		{
			const FString Prompt = Step->GetStringField(TEXT("door"));

			Steps.Add({ 0.3f, [this, Prompt, Where]()
			{
				const ATownGameMode* Town = GetTown();
				const int32 Door = Town->GetPlace()->Doors.IndexOfByPredicate([&](const FTownDoor& One) { return One.Prompt.Contains(Prompt) && Town->Holds(One.When); });

				if (Door == INDEX_NONE)
				{
					AddError(FString::Printf(TEXT("%s: there is nothing here to use called \"%s\", or its time is not now"), *Where, *Prompt));
					return;
				}

				const FVector At = Town->GetPlace()->Doors[Door].Place;

				StandOn(FVector2D(At.X, At.Y), 0.0f);
			}, Ready });

			Steps.Add({ 0.4f, [this, Prompt, Where]()
			{
				ATownGameMode* Town = GetTown();
				const int32 Door = Town->GetPlace()->Doors.IndexOfByPredicate([&](const FTownDoor& One) { return One.Prompt.Contains(Prompt) && Town->Holds(One.When); });

				if (Door == INDEX_NONE)
				{
					return;
				}

				Town->Tick(0.0f);

				if (Town->GetDoorInReach() != Door || Town->GetPersonInReach() != INDEX_NONE)
				{
					AddError(FString::Printf(TEXT("%s: \"%s\" is not what is in reach (door %d, person %d)"), *Where, *Prompt, Town->GetDoorInReach(), Town->GetPersonInReach()));
					return;
				}

				Town->Interact();
			} });

			continue;
		}

		Steps.Add({ 0.25f, [this, Step, Where, SetMarks]()
		{
			ATownGameMode* Town = GetTown();
			UGutGameInstance* Game = GetRun();

			if (Step->HasField(TEXT("expect")))
			{
				TArray<FString> Terms;
				Step->GetStringField(TEXT("expect")).ParseIntoArrayWS(Terms);

				for (const FString& Term : Terms)
				{
					if (!Town->Holds(Term))
					{
						FString Key = Term;

						for (const TCHAR* Sign : { TEXT(">="), TEXT("<="), TEXT("!="), TEXT("="), TEXT(">"), TEXT("<") })
						{
							if (FString Left, Right; Key.Split(Sign, &Left, &Right))
							{
								Key = Left;
								break;
							}
						}

						Key.RemoveFromStart(TEXT("!"));

						AddError(FString::Printf(TEXT("%s: expected %s, and %s is %d"), *Where, *Term, *Key, Town->GetMark(FName(*Key))));
					}
				}
			}

			if (Step->HasField(TEXT("set")))
			{
				Town->Apply(Step->GetStringField(TEXT("set")));
			}

			if (Step->HasField(TEXT("thrown")))
			{
				Town->Thrown = static_cast<int32>(Step->GetNumberField(TEXT("thrown")));
			}

			// Somebody here can be fought now, by an answer of theirs whose time it is, and how it comes out will be written
			// under this mark: the one the story reads. (A test cannot fight in the cage: it says how the fight came out
			// with "set". Until 4 December nothing looked at whether the game would begin the fight, or under what name,
			// and for seven people it began nothing or wrote the outcome where no rule read it.)
			if (Step->HasField(TEXT("can_fight")))
			{
				const FString Name = Step->GetStringField(TEXT("can_fight"));
				const FString Mark = Step->HasField(TEXT("under")) ? Step->GetStringField(TEXT("under")) : FString();
				const int32 Who = Find(Name, Step->HasField(TEXT("when")) ? Step->GetStringField(TEXT("when")) : FString());
				const UTownPlaceData* Place = Town->GetPlace();

				if (Who == INDEX_NONE || !Place || !Place->People.IsValidIndex(Who))
				{
					AddError(FString::Printf(TEXT("%s: %s is not here to be fought"), *Where, *Name));
				}
				else
				{
					const FTownPerson& Person = Place->People[Who];
					bool bOffered = false;

					for (const FTownLine& Line : Person.Lines)
					{
						for (const FTownAnswer& Answer : Line.Answers)
						{
							bOffered |= (Answer.Deed == ETownDeed::Beat || Answer.Deed == ETownDeed::Take || Answer.Deed == ETownDeed::Rob || Answer.Deed == ETownDeed::Stand)
								&& Town->Holds(Line.When) && Town->Holds(Answer.When);
						}
					}

					if (!bOffered)
					{
						AddError(FString::Printf(TEXT("%s: %s has no answer now that begins a fight"), *Where, *Name));
					}

					if (Person.Taken.IsNone())
					{
						AddError(FString::Printf(TEXT("%s: %s has no mark to be fought under, and the game will begin nothing"), *Where, *Name));
					}
					else if (!Mark.IsEmpty() && Person.Taken.ToString() != Mark)
					{
						AddError(FString::Printf(TEXT("%s: the fight with %s will be told under %s, and %s was expected"), *Where, *Name, *Person.Taken.ToString(), *Mark));
					}
				}
			}

			// an ending is being told: which, what is on its cards and what is not; and its cards are turned to the last
			if (Step->HasField(TEXT("ending")))
			{
				const FString Key = Step->GetStringField(TEXT("ending"));

				if (!Town->IsEnding() || Town->GetMark(FName(*(FString(TEXT("ended.")) + Key))) == 0)
				{
					AddError(FString::Printf(TEXT("%s: the ending \"%s\" is not being told"), *Where, *Key));
				}
				else
				{
					FString All;
					int32 Cards = 0;

					while (Town->IsEnding() && Cards < 200)
					{
						All += Town->GetEndingWords() + TEXT("\n");
						++Cards;

						Town->NextEndingCard();
					}

					const TArray<TSharedPtr<FJsonValue>>* Wanted = nullptr;

					if (Step->TryGetArrayField(TEXT("shows"), Wanted))
					{
						for (const TSharedPtr<FJsonValue>& One : *Wanted)
						{
							if (!All.Contains(One->AsString()))
							{
								AddError(FString::Printf(TEXT("%s: the ending \"%s\" has no card with \"%s\" on it. Its %d cards: %s"), *Where, *Key, *One->AsString(), Cards, *All.Replace(TEXT("\n"), TEXT(" / "))));
							}
						}
					}

					if (Step->TryGetArrayField(TEXT("hides"), Wanted))
					{
						for (const TSharedPtr<FJsonValue>& One : *Wanted)
						{
							if (All.Contains(One->AsString()))
							{
								AddError(FString::Printf(TEXT("%s: the ending \"%s\" has a card with \"%s\" on it, and should not"), *Where, *Key, *One->AsString()));
							}
						}
					}
				}
			}

			// what somebody's counter asks today for one thing on it
			if (Step->HasField(TEXT("asks")))
			{
				const FString Keeper = Step->GetStringField(TEXT("asks"));
				const FString Thing = Step->GetStringField(TEXT("for"));
				const float Litres = static_cast<float>(Step->GetNumberField(TEXT("litres")));
				const int32 Who = Find(Keeper, FString());

				if (Who == INDEX_NONE)
				{
					AddError(FString::Printf(TEXT("%s: there is no %s here to ask a price of"), *Where, *Keeper));
				}
				else
				{
					// a stall, or (of somebody who keeps none) the armour counter
					const bool bStall = Town->GetPlace() && Town->GetPlace()->People.IsValidIndex(Who)
						&& (!Town->GetPlace()->People[Who].Sells.IsEmpty() || !Town->GetPlace()->People[Who].Buys.IsEmpty());

					if (bStall)
					{
						Town->OpenStall(Who);
					}
					else
					{
						Town->OpenShop(Who);
					}

					// somebody who will not serve the player: the stall does not open
					if (Step->HasField(TEXT("shut")))
					{
						if (Town->IsShopping())
						{
							AddError(FString::Printf(TEXT("%s: %s serves the player, and was to refuse"), *Where, *Keeper));
							Town->CloseShop();
						}

						return;
					}

					if (!Town->IsShopping())
					{
						AddError(FString::Printf(TEXT("%s: %s will not serve the player"), *Where, *Keeper));
						return;
					}

					const TArray<FTownShopLine> Lines = bStall ? Town->GetStallLines() : Town->GetShopLines();
					const FTownShopLine* Line = Lines.FindByPredicate([&Thing](const FTownShopLine& One) { return One.Name.Contains(Thing); });

					if (!Line)
					{
						AddError(FString::Printf(TEXT("%s: %s has no %s on the counter"), *Where, *Keeper, *Thing));
					}
					else if (!FMath::IsNearlyEqual(Line->Price, Litres, 0.01f))
					{
						AddError(FString::Printf(TEXT("%s: %s asks %.1f L for %s, and %.1f L was expected"), *Where, *Keeper, Line->Price, *Thing, Litres));
					}

					Town->CloseShop();
				}
			}

			// a thing that can be gone (a place list's "gone"), by its model's name: there, or taken away
			for (const TCHAR* Asked : { TEXT("thing_here"), TEXT("thing_gone") })
			{
				if (Step->HasField(Asked))
				{
					const FString Name = Step->GetStringField(Asked);
					const bool bWanted = FString(Asked) == TEXT("thing_gone");

					if (Town->IsThingGone(Name) != bWanted)
					{
						AddError(FString::Printf(TEXT("%s: the %s %s"), *Where, *Name, bWanted ? TEXT("was to be gone, and stands there") : TEXT("was to stand there, and is gone")));
					}
				}
			}

			for (const TCHAR* Asked : { TEXT("here"), TEXT("gone") })
			{
				if (Step->HasField(Asked))
				{
					const FString Name = Step->GetStringField(Asked);
					const FString When = Step->HasField(TEXT("when")) ? Step->GetStringField(TEXT("when")) : FString();
					const int32 Who = Find(Name, When);
					const bool bHere = Who != INDEX_NONE && Town->GetPeople().IsValidIndex(Who) && Town->GetPeople()[Who] && Town->Holds(Town->GetPlace()->People[Who].When);

					if (bHere != (FString(Asked) == TEXT("here")))
					{
						AddError(FString::Printf(TEXT("%s: %s was to be %s, and is not"), *Where, *Name, Asked));
					}
				}
			}

			if (Step->HasField(TEXT("told")))
			{
				if (const FString Words = Step->GetStringField(TEXT("told")); !Town->GetNotice().Contains(Words))
				{
					AddError(FString::Printf(TEXT("%s: was to be told \"%s\", and was told \"%s\""), *Where, *Words, *Town->GetNotice()));
				}
			}

			if (Step->HasField(TEXT("outcome")))
			{
				if (!Game->Taking.bOn)
				{
					AddError(FString::Printf(TEXT("%s: no fight was begun to end"), *Where));
				}

				Game->Taking.Outcome = static_cast<int32>(Step->GetNumberField(TEXT("outcome")));
				Game->bSandbox = false;
			}

			if (Step->HasField(TEXT("put_up")))
			{
				// (whatever the sale was doing by itself is done with first)
				for (int32 i = 0; i < 400 && Town->GetAuction().bOn; ++i)
				{
					Town->UpdateAuction(10.0f);
				}

				if (!Town->PutUpMarked(FName(*Step->GetStringField(TEXT("put_up")))))
				{
					AddError(FString::Printf(TEXT("%s: nobody is on today's book under \"%s\""), *Where, *Step->GetStringField(TEXT("put_up"))));
				}
			}

			if (Step->HasField(TEXT("bid")))
			{
				// so many times: the player bids, and whoever will answer answers
				for (int32 i = 0; i < static_cast<int32>(Step->GetNumberField(TEXT("bid"))) && Town->GetAuction().bOn; ++i)
				{
					if (Town->GetAuction().Leader != 0 && !Town->BidNext())
					{
						AddError(FString::Printf(TEXT("%s: bid %d was refused, at %.0f L"), *Where, i + 1, Town->GetAuction().Bid));
						break;
					}

					Town->UpdateAuction(10.0f);
				}
			}

			if (Step->HasField(TEXT("hammer")))
			{
				for (int32 i = 0; i < 400 && Town->GetAuction().bOn; ++i)
				{
					Town->UpdateAuction(10.0f);
				}

				if (Town->GetAuction().bOn)
				{
					AddError(FString::Printf(TEXT("%s: the hammer never fell"), *Where));
				}
			}

			if (Step->HasField(TEXT("shot")))
			{
				GutTests::Screenshot(*Step->GetStringField(TEXT("shot")));
			}
		}, Ready });
	}

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));
	ADD_LATENT_AUTOMATION_COMMAND(FPutBack(Was));

	return true;
}

/**
 *  Ashmarket.Look.Listed   fixed views of a place saved as pictures, one test to each list in Tools/looks/. Not part of a
 *                          test run; rendered (Tools/run_gut_tests.sh --render). -GutLookOnly= keeps the views whose name
 *                          has it.
 *
 *      {"place": "The Pump", "marks": "p1=2", "views": [{"name": "pump_01_coming_in", "from": [x, y, z], "at": [x, y, z], "fov": 70}]}
 *
 *  Places are in the map's own metres (x east, y north, z up), as the place's own list has them.
 */
IMPLEMENT_COMPLEX_AUTOMATION_TEST(FTownLookListedTest, "Ashmarket.Look.Listed", GutTests::Flags)

void FTownLookListedTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	TArray<FString> Found;
	IFileManager::Get().FindFiles(Found, *(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Tools/looks")) / TEXT("*.json")), true, false);
	Found.Sort();

	for (const FString& File : Found)
	{
		OutBeautifiedNames.Add(FPaths::GetBaseFilename(File));
		OutTestCommands.Add(File);
	}
}

bool FTownLookListedTest::RunTest(const FString& Parameters)
{
	using namespace TownTests;
	using namespace ToldTests;

	FString Text;
	TSharedPtr<FJsonObject> List;

	if (!FFileHelper::LoadFileToString(Text, *(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Tools/looks")) / Parameters)) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), List) || !List.IsValid())
	{
		AddError(FString::Printf(TEXT("%s could not be read as a list"), *Parameters));
		return false;
	}

	const FString Level = FindLevel(List->GetStringField(TEXT("place")));
	const TArray<TSharedPtr<FJsonValue>>* Views = nullptr;

	if (Level.IsEmpty() || !List->TryGetArrayField(TEXT("views"), Views))
	{
		AddError(FString::Printf(TEXT("%s names no place there is, or has no views"), *Parameters));
		return false;
	}

	TSharedRef<FWas> Was = MakeShared<FWas>();

	if (UGutGameInstance* Run = GetRun())
	{
		Was->Story = Run->Story;
		Was->Stable = Run->Stable;
		Was->bLadder = Run->bLadderStarted;
		Was->Ladder = Run->Ladder;
		Was->RungStart = Run->LadderAtRungStart;
		Was->Bag = Run->Bag;
		Was->Needs = Run->Needs;
		Was->Forced = Run->bStreetForced;
		Was->bKept = true;

		Run->bStreetForced = true;
		Run->Story = FTownStoryState();

		TArray<FString> Terms;
		(List->HasField(TEXT("marks")) ? List->GetStringField(TEXT("marks")) : FString()).ParseIntoArrayWS(Terms);

		for (const FString& Term : Terms)
		{
			FString Key, Figure;

			if (Term.Split(TEXT("="), &Key, &Figure))
			{
				Run->Story.Marks.Add(FName(*Key), FCString::Atoi(*Figure));
			}
		}
	}

	if (!AutomationOpenMap(Level, true))
	{
		AddError(FString::Printf(TEXT("Could not open %s"), *Level));
		return false;
	}

	FString Only;
	FParse::Value(FCommandLine::Get(), TEXT("GutLookOnly="), Only);

	TSharedRef<TWeakObjectPtr<ACameraActor>> Camera = MakeShared<TWeakObjectPtr<ACameraActor>>();

	TArray<FScript::FStep> Steps;

	Steps.Add({ 10.0f, [Camera]()
	{
		UWorld* World = GetTown()->GetWorld();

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

	for (const TSharedPtr<FJsonValue>& Entry : *Views)
	{
		const TSharedPtr<FJsonObject> View = Entry->AsObject();
		const FString Name = View->GetStringField(TEXT("name"));

		if (!Only.IsEmpty() && !Name.Contains(Only))
		{
			continue;
		}

		const auto Read = [&View](const TCHAR* Field)
		{
			const TArray<TSharedPtr<FJsonValue>>& Given = View->GetArrayField(Field);

			// the map's metres, as the level has them
			return Given.Num() == 3 ? FVector((Given[1]->AsNumber() - 208.0) * 100.0, (Given[0]->AsNumber() - 95.0) * 100.0, (Given[2]->AsNumber() - 3.0) * 100.0) : FVector::ZeroVector;
		};

		const FVector From = Read(TEXT("from"));
		const FVector At = Read(TEXT("at"));
		const float FieldOfView = View->HasField(TEXT("fov")) ? static_cast<float>(View->GetNumberField(TEXT("fov"))) : 70.0f;

		Steps.Add({ 0.1f, [Camera, From, At, FieldOfView]()
		{
			if (ACameraActor* Seen = Camera->Get())
			{
				Seen->SetActorLocationAndRotation(From, (At - From).Rotation());
				Seen->GetCameraComponent()->SetFieldOfView(FieldOfView);
				Seen->GetCameraComponent()->SetConstraintAspectRatio(false);
			}
		} });

		Steps.Add({ 1.2f, [Name]() { GutTests::Screenshot(Name); } });
	}

	// The last picture is taken a frame or more after it is asked for: the story is not put back until it has been.
	// (Put back at once, whatever the story had taken away stood again in the last picture of every list: 4 December.)
	Steps.Add({ 1.5f, []() {} });

	ADD_LATENT_AUTOMATION_COMMAND(FScript(this, MoveTemp(Steps)));
	ADD_LATENT_AUTOMATION_COMMAND(FPutBack(Was));

	return true;
}

#endif

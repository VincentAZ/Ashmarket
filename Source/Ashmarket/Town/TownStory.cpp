// Ashmarket: the town outside the cage.
//
// What the town knows of the player and does about it: the marks, what is asked of them and what changes them, and who
// is in a place because of them. The rest of ATownGameMode is in TownGameMode.cpp.

#include "TownGameMode.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GutFighter.h"
#include "GutGameInstance.h"
#include "GutGameMode.h"
#include "GutSound.h"

DEFINE_LOG_CATEGORY_STATIC(LogTownStory, Log, All);

namespace TownStoryWords
{
	/** A mark that is one of the powers' standing begins with this */
	const TCHAR* const Standing = TEXT("st.");

	/** A mark that is how many of a good are in the bag begins with this */
	const TCHAR* const Bag = TEXT("bag.");

	/** In what is done: walks whoever is talked to along a way of theirs */
	const TCHAR* const Walk = TEXT("walk:");

	/** In what is done: makes a sound of a kind, so many times ("sound:gate_bell*3"), this long apart */
	const TCHAR* const Sound = TEXT("sound:");

	/**
	 *  In what is done: the screen goes dark for so many seconds ("dark:6"), with what the answer has written in the
	 *  player's own account of it (its Log) set on the dark. What nobody is shown: a night in a room at the Velvet Tin.
	 */
	const TCHAR* const Dark = TEXT("dark:");

	/** In what is done: the story ends, this way ("end:walk"): see FTownEnding */
	const TCHAR* const End = TEXT("end:");

	/** In what is done: so much of the player's own hurt is mended ("mend:30") */
	const TCHAR* const Mend = TEXT("mend:");

	/** In what is done: the player is steadied, which is worth a tenth more wind in the next fight of their own */
	const TCHAR* const Compose = TEXT("compose");

	/** "hand:took.finch": whoever was taken under that mark is taken off the player's hands */
	const TCHAR* const Hand = TEXT("hand:");

	/**
	 *  "lead:f2.lund": whoever is being talked to comes away behind the player, wrists tied as somebody bought is led, and
	 *  is the player's under that mark ("held.f2.lund") until handed over ("hand:f2.lund"). The mark itself is set, so that
	 *  somebody who stands only while it is nought ("when": "!f2.lund") is not stood there again.
	 */
	const TCHAR* const Lead = TEXT("lead:");

	/** "held.took.finch", asked of the marks: 1 while the player holds whoever was taken under that mark */
	const TCHAR* const Held = TEXT("held.");
	const float SoundApart = 1.9f;

	/** The ways somebody comes into a place and goes out of it when the marks say they are there, or are not */
	const FName WayIn("in");
	const FName WayOut("out");

	/** Splits a term at its sign: the mark before it, the figure after. False if it has none of the signs given. */
	bool Split(const FString& Term, const TArray<const TCHAR*>& Signs, FString& OutKey, FString& OutSign, FString& OutFigure)
	{
		for (const TCHAR* Sign : Signs)
		{
			if (int32 At = Term.Find(Sign, ESearchCase::CaseSensitive, ESearchDir::FromStart, 1); At > 0)
			{
				OutKey = Term.Left(At);
				OutSign = Sign;
				OutFigure = Term.Mid(At + FCString::Strlen(Sign));
				return true;
			}
		}

		return false;
	}
}

int32 ATownGameMode::GetMark(const FName& Key) const
{
	const UGutGameInstance* GameInstance = GetGutGameInstance();

	if (!GameInstance)
	{
		return 0;
	}

	const FString Named = Key.ToString();

	if (Named == TEXT("water"))
	{
		const float* Held = GetMarketWater();

		return Held ? FMath::FloorToInt(FMath::Max(*Held, 0.0f) + 0.01f) : 0;
	}

	if (Named.StartsWith(TownStoryWords::Held))
	{
		return FindHeld(FName(*Named.Mid(FCString::Strlen(TownStoryWords::Held)))) != INDEX_NONE ? 1 : 0;
	}

	// how many of those behind the player are theirs to sell
	if (Named == TEXT("tow"))
	{
		return GetTowToSell();
	}

	if (Named == TEXT("day"))
	{
		return GameInstance->GetDay();
	}

	// what is owed to Ham Rask, and the two parts of it he deals in
	if (Named == TEXT("bill") || Named == TEXT("bill.half") || Named == TEXT("bill.fifth"))
	{
		const float Owed = FMath::Max(GameInstance->Ladder.Debt, 0.0f);

		return FMath::CeilToInt((Named == TEXT("bill") ? Owed : Named == TEXT("bill.half") ? Owed * 0.5f : Owed * 0.2f) - 0.01f);
	}

	// what became of Sable, the cellmate, in the third fight: 1 dead, 2 alive (who would not finish the player), 0 not
	// yet fought. Read from the cage's own roll of the dead: Sable is the third of the first rank.
	if (Named == TEXT("sable"))
	{
		if (const int32 Said = GameInstance->Story.Marks.FindRef(FName("sable.test")))
		{
			return Said;
		}

		return GameInstance->Roster.Dead.Contains(2) ? 1 : (GameInstance->bLadderStarted && GameInstance->Ladder.Rank >= 1) ? 2 : 0;
	}

	// what a litre buys, in hundredths of an ordinary day's: 200 in the drought
	if (Named == TEXT("price"))
	{
		return FMath::RoundToInt(GameInstance->GetPumpPrice() * 100.0f);
	}

	if (Named == TEXT("owns"))
	{
		return GameInstance->Stable.Fighters.Num();
	}

	// a card the town's story has posted in the Gut is waiting to be fought (Ham Rask's; Mother Ledger's, under Law 4)
	if (Named == TEXT("card"))
	{
		return GameInstance->GetStoryCard().bPosted ? 1 : 0;
	}

	if (Named == TEXT("name"))
	{
		return GameInstance->Ladder.Name;
	}

	if (Named == TEXT("fighter"))
	{
		if (const int32 Said = GameInstance->Story.Marks.FindRef(FName("fighter.test")))
		{
			return Said;
		}

		return GameInstance->bLadderStarted ? 1 : 0;
	}

	if (Named.StartsWith(TownStoryWords::Bag))
	{
		return GameInstance->GetBagCount(FName(*Named.Mid(FCString::Strlen(TownStoryWords::Bag))));
	}

	// how many of the powers' pieces of work are ended, of them all ("done") or of one ("done.wardens")
	if (Named == TEXT("done") || Named.StartsWith(TEXT("done.")))
	{
		const FName Power = Named.Len() > 5 ? FName(*Named.Mid(5)) : NAME_None;

		int32 Ended = 0;

		for (const FTownMission& Mission : StoryData ? StoryData->Missions : TArray<FTownMission>())
		{
			if (const int32* Stands = GameInstance->Story.Marks.Find(Mission.Key); Stands && *Stands >= TownStory::Ended && !Mission.Faction.IsNone() && (Power.IsNone() || Mission.Faction == Power))
			{
				++Ended;
			}
		}

		return Ended;
	}

	if (const int32* Kept = GameInstance->Story.Marks.Find(Key))
	{
		return *Kept;
	}

	if (const int32* Begins = StoryData ? StoryData->Starts.Find(Key) : nullptr)
	{
		return *Begins;
	}

	return 0;
}

void ATownGameMode::SetMark(const FName& Key, int32 Value)
{
	if (UGutGameInstance* GameInstance = GetGutGameInstance())
	{
		GameInstance->Story.Marks.Add(Key, Value);
	}
}

bool ATownGameMode::Holds(const FString& When, FString* OutLacking) const
{
	TArray<FString> Terms;
	When.ParseIntoArrayWS(Terms);

	for (const FString& Term : Terms)
	{
		TArray<FString> Either;
		Term.ParseIntoArray(Either, TEXT("|"));

		bool bAny = false;

		for (const FString& One : Either)
		{
			FString Key, Sign, Figure;

			if (One.StartsWith(TEXT("!")))
			{
				bAny = GetMark(FName(*One.Mid(1))) == 0;
			}
			else if (TownStoryWords::Split(One, { TEXT(">="), TEXT("<="), TEXT("!="), TEXT("="), TEXT(">"), TEXT("<") }, Key, Sign, Figure))
			{
				const int32 Stands = GetMark(FName(*Key));
				// (a figure may be another mark's: "day>=@w3.until")
				const int32 Asked = Figure.StartsWith(TEXT("@")) ? GetMark(FName(*Figure.Mid(1))) : FCString::Atoi(*Figure);

				bAny = Sign == TEXT(">=") ? Stands >= Asked : Sign == TEXT("<=") ? Stands <= Asked : Sign == TEXT("!=") ? Stands != Asked
					: Sign == TEXT("=") ? Stands == Asked : Sign == TEXT(">") ? Stands > Asked : Stands < Asked;
			}
			else
			{
				bAny = GetMark(FName(*One)) != 0;
			}

			if (bAny)
			{
				break;
			}
		}

		if (!bAny)
		{
			if (OutLacking)
			{
				*OutLacking = Term;
			}

			return false;
		}
	}

	return true;
}

FString ATownGameMode::GetMarkName(const FName& Key) const
{
	const FString Named = Key.ToString();

	if (Named.StartsWith(TownStoryWords::Standing))
	{
		const FName Power(*Named.Mid(FCString::Strlen(TownStoryWords::Standing)));

		if (const FTownFaction* Faction = StoryData ? StoryData->Factions.FindByPredicate([&Power](const FTownFaction& One) { return One.Key == Power; }) : nullptr)
		{
			return Faction->Name;
		}

		return Power.ToString();
	}

	if (Named == TEXT("trust") || Named == TEXT("fear") || Named == TEXT("heat"))
	{
		return Named.Left(1).ToUpper() + Named.Mid(1);
	}

	return FString();
}

FString ATownGameMode::Apply(const FString& Does)
{
	UGutGameInstance* GameInstance = GetGutGameInstance();

	if (!GameInstance || Does.IsEmpty())
	{
		return FString();
	}

	// (a dark asked for by something done before this, and never begun by whoever did it, is not left to fall on this)
	DarkAsked = 0.0f;

	TArray<FString> Terms;
	Does.ParseIntoArrayWS(Terms);

	TArray<FString> Told;

	for (const FString& Whole : Terms)
	{
		// something asked in brackets before a term: it is done only if that holds, as things stand now
		FString Term = Whole;

		if (FString Asked, Rest; Whole.StartsWith(TEXT("(")) && Whole.Mid(1).Split(TEXT(")"), &Asked, &Rest))
		{
			if (!Holds(Asked))
			{
				continue;
			}

			Term = Rest;
		}

		if (Term.StartsWith(TownStoryWords::Walk))
		{
			// whoever is being talked to goes off along a way of theirs, and is gone at its end if the marks no longer have them here
			if (!WalkPerson(TalkingTo, FName(*Term.Mid(FCString::Strlen(TownStoryWords::Walk))), false))
			{
				UE_LOG(LogTownStory, Warning, TEXT("Story: \"%s\": nobody is being talked to who has that way"), *Term);
			}

			continue;
		}

		if (Term.StartsWith(TownStoryWords::Lead))
		{
			// whoever stands in the place under that mark ("taken": "c2.cap1"), or failing that whoever is being talked to
			const FName Under(*Term.Mid(FCString::Strlen(TownStoryWords::Lead)));
			const int32 Marked = PlaceData ? PlaceData->People.IndexOfByPredicate([&Under](const FTownPerson& One) { return One.Taken == Under; }) : INDEX_NONE;

			if (!LeadPerson((Marked != INDEX_NONE && People.IsValidIndex(Marked) && People[Marked]) ? Marked : TalkingTo, Under))
			{
				UE_LOG(LogTownStory, Warning, TEXT("Story: \"%s\": nobody is being talked to who can be led away"), *Term);
			}

			continue;
		}

		if (Term.StartsWith(TownStoryWords::Hand))
		{
			FName Handed(*Term.Mid(FCString::Strlen(TownStoryWords::Hand)));

			// "hand:*": whoever is first behind the player and theirs to hand over, whatever they were taken as
			if (Handed == FName("*"))
			{
				Handed = NAME_None;

				for (const FTownTow& One : Tow)
				{
					if (GameInstance->Stable.Fighters.IsValidIndex(One.Fighter) && GameInstance->Stable.Fighters[One.Fighter].bOwned)
					{
						FGutStableFighter& First = GameInstance->Stable.Fighters[One.Fighter];

						// (somebody bought at the book has no mark of their own: given one for the handing)
						if (First.TakenAs.IsNone())
						{
							First.TakenAs = FName("handed.over");
						}

						Handed = First.TakenAs;
						break;
					}
				}
			}

			if (!HandOver(Handed))
			{
				UE_LOG(LogTownStory, Log, TEXT("Story: \"%s\": the player holds nobody taken under that mark"), *Term);
			}

			continue;
		}

		if (Term.StartsWith(TownStoryWords::End))
		{
			// asked for here, and begun once whatever was being said is put away
			EndingAsked = FName(*Term.Mid(FCString::Strlen(TownStoryWords::End)));
			continue;
		}

		if (Term.StartsWith(TownStoryWords::Dark))
		{
			// asked for here, and begun by whoever applied this once they know what is to be written on it
			DarkAsked = FMath::Clamp(FCString::Atof(*Term.Mid(FCString::Strlen(TownStoryWords::Dark))), 1.0f, 20.0f);
			continue;
		}

		if (Term.StartsWith(TownStoryWords::Mend))
		{
			const float Had = GameInstance->Needs.Hurt;

			GameInstance->Needs.Add(0.0f, 0.0f, -FMath::Abs(FCString::Atof(*Term.Mid(FCString::Strlen(TownStoryWords::Mend)))));

			if (Had - GameInstance->Needs.Hurt >= 1.0f)
			{
				Told.Add(TEXT("your hurts are eased"));
			}

			continue;
		}

		if (Term == TownStoryWords::Compose)
		{
			if (!GameInstance->Needs.bComposed)
			{
				Told.Add(TEXT("steadied: a tenth more wind in your next fight"));
			}

			GameInstance->Needs.bComposed = true;
			continue;
		}

		if (Term.StartsWith(TownStoryWords::Sound))
		{
			FString Kind = Term.Mid(FCString::Strlen(TownStoryWords::Sound));
			FString Times;

			if (Kind.Split(TEXT("*"), &Kind, &Times))
			{
				Kind.TrimStartAndEndInline();
			}

			for (int32 i = 0; i < FMath::Clamp(Times.IsEmpty() ? 1 : FCString::Atoi(*Times), 1, 12); ++i)
			{
				SoundsDue.Emplace(FName(*Kind), GetWorld()->GetTimeSeconds() + 0.6f + (i * TownStoryWords::SoundApart));
			}

			continue;
		}

		FString Key, Sign, Figure;

		if (!TownStoryWords::Split(Term, { TEXT("="), TEXT("+"), TEXT("-") }, Key, Sign, Figure))
		{
			UE_LOG(LogTownStory, Warning, TEXT("Story: \"%s\" does nothing: it has no =, + or -"), *Term);
			continue;
		}

		// a throw of a die: "=?4" is one to four
		int32 By = Figure.StartsWith(TEXT("?")) ? FMath::RandRange(1, FMath::Max(1, FCString::Atoi(*Figure.Mid(1)))) : FCString::Atoi(*Figure);

		// another mark's figure, and so many more or fewer: "w3.until=@day+3"
		if (Figure.StartsWith(TEXT("@")))
		{
			FString Other = Figure.Mid(1);
			FString More;
			int32 Turn = 1;

			if (Other.Split(TEXT("+"), &Other, &More))
			{
				Turn = 1;
			}
			else if (Other.Split(TEXT("-"), &Other, &More))
			{
				Turn = -1;
			}

			By = GetMark(FName(*Other)) + (Turn * FCString::Atoi(*More));
		}

		if (Figure.StartsWith(TEXT("?")) && Thrown.IsSet())
		{
			By = Thrown.GetValue();
		}

		const FName Mark(*Key);

		// water is what the player holds, and is never taken below nothing
		if (Key == TEXT("water"))
		{
			float* Held = GetMarketWater();

			if (!Held || Sign == TEXT("="))
			{
				UE_LOG(LogTownStory, Warning, TEXT("Story: \"%s\": there is no water to change, or it was to be set outright"), *Term);
				continue;
			}

			const float Change = Sign == TEXT("+") ? By : -FMath::Min(static_cast<float>(By), FMath::Max(*Held, 0.0f));

			*Held += Change;

			// the three ways of holding water are one purse
			GameInstance->ShareWater();

			if (!FMath::IsNearlyZero(Change))
			{
				Told.Add(Change > 0.0f ? FString::Printf(TEXT("%.0f L paid to you: you hold %.0f"), Change, FMath::Max(*Held, 0.0f)) : FString::Printf(TEXT("%.0f L paid: you hold %.0f"), -Change, FMath::Max(*Held, 0.0f)));
			}

			continue;
		}

		// what is owed to Ham Rask: paid down, or added to
		if (Key == TEXT("bill"))
		{
			float& Owed = GameInstance->Ladder.Debt;
			const float Was = Owed;

			Owed = FMath::Max(0.0f, Sign == TEXT("=") ? static_cast<float>(By) : Sign == TEXT("+") ? Owed + By : Owed - By);

			GameInstance->LadderAtRungStart.Debt = Owed;

			if (!FMath::IsNearlyEqual(Was, Owed))
			{
				Told.Add(Owed > 0.0f ? FString::Printf(TEXT("You owe Ham Rask %.0f L"), Owed) : FString(TEXT("You owe Ham Rask nothing")));
			}

			continue;
		}

		if (Key.StartsWith(TownStoryWords::Bag))
		{
			const FName Good(*Key.Mid(FCString::Strlen(TownStoryWords::Bag)));
			const int32 Had = GameInstance->GetBagCount(Good);
			const int32 Has = FMath::Max(0, Sign == TEXT("=") ? By : Sign == TEXT("+") ? Had + By : Had - By);

			GameInstance->AddToBag(Good, Has - Had);

			if (Has != Had)
			{
				Told.Add(FString::Printf(TEXT("%s: %s your bag"), *GetGoodName(Good), Has > Had ? TEXT("in") : TEXT("out of")));
			}

			continue;
		}

		const int32 Stood = GetMark(Mark);

		int32 Stands = Sign == TEXT("=") ? By : Sign == TEXT("+") ? Stood + By : Stood - By;

		if (Key.StartsWith(TownStoryWords::Standing))
		{
			Stands = FMath::Clamp(Stands, -100, 100);
		}
		else if (Key == TEXT("trust") || Key == TEXT("fear"))
		{
			Stands = FMath::Clamp(Stands, 0, 100);
		}
		else if (Key == TEXT("heat"))
		{
			Stands = FMath::Clamp(Stands, 0, 5);

			// two clean days from the last thing held against the player, the least of it is forgotten
			if (Stands > Stood)
			{
				GameInstance->Story.Marks.Add(FName("heat.cool"), GameInstance->GetDay() + 2);
			}
		}

		GameInstance->Story.Marks.Add(Mark, Stands);

		if (const FString Called = GetMarkName(Mark); !Called.IsEmpty() && Stands != Stood)
		{
			Told.Add(FString::Printf(TEXT("%s %s%d"), *Called, Stands > Stood ? TEXT("+") : TEXT("−"), FMath::Abs(Stands - Stood)));
		}

		UE_LOG(LogTownStory, Log, TEXT("Story: %s was %d, is %d"), *Key, Stood, Stands);
	}

	// who is in the place may have changed with them
	RefreshPresent();

	// and what is so now that was not before
	if (const FString Came = ApplyAlways(); !Came.IsEmpty())
	{
		Told.Add(Came);
	}

	return FString::Join(Told, TEXT("  ·  "));
}

FString ATownGameMode::ApplyAlways()
{
	if (bInAlways || !StoryData || StoryData->Always.IsEmpty())
	{
		return FString();
	}

	TGuardValue<bool> Guard(bInAlways, true);

	TArray<FString> Told;

	// (one thing coming to be so may be another's time: asked round again, and not for ever)
	for (int32 Round = 0; Round < 6; ++Round)
	{
		bool bAny = false;

		for (const FTownRule& Rule : StoryData->Always)
		{
			if (Rule.Does.IsEmpty() || !Holds(Rule.When))
			{
				continue;
			}

			// copied: the list is the asset's own
			const FString Does = Rule.Does;
			const FString Came = Apply(Does);

			WriteLog(Rule.Log);

			if (!Rule.Said.IsEmpty())
			{
				Told.Add(Rule.Said);
			}

			if (!Came.IsEmpty())
			{
				Told.Add(Came);
			}

			UE_LOG(LogTownStory, Log, TEXT("Story: it is so now: %s (%s)"), *Rule.When, *Does);

			bAny = true;
		}

		if (!bAny)
		{
			break;
		}
	}

	return FString::Join(Told, TEXT("  ·  "));
}

bool ATownGameMode::LeadPerson(int32 Person, const FName& Mark)
{
	UGutGameInstance* GameInstance = GetGutGameInstance();
	const AGutGameMode* Rules = GetCageRules();

	if (!GameInstance || !PlaceData || !PlaceData->People.IsValidIndex(Person) || !People.IsValidIndex(Person) || !People[Person] || Mark.IsNone() || FindHeld(Mark) != INDEX_NONE)
	{
		return false;
	}

	const FTownPerson& Who = PlaceData->People[Person];

	// Kept as somebody bought is kept, so that they follow from place to place and can be handed over, or sold: but
	// nobody is made an owner by walking somebody somewhere, and their story is not told for it.
	FGutStableState Stable = GetOwnerState();

	FGutStableFighter Comes;
	Comes.FighterName = FText::FromString(Who.Name);
	Comes.TakenAs = Mark;
	Comes.Body = Who.Body;
	Comes.Strength = Who.Fights.IsValidIndex(0) ? Who.Fights[0] : 1;
	Comes.Speed = Who.Fights.IsValidIndex(1) ? Who.Fights[1] : 1;
	Comes.Nerve = Who.Fights.IsValidIndex(2) ? Who.Fights[2] : 1;
	Comes.Cunning = Who.Fights.IsValidIndex(3) ? Who.Fights[3] : 1;
	Comes.bOwned = true;
	Comes.bInTow = true;
	Comes.Price = Rules ? Rules->GetBlockPrice(Comes) : 18.0f;

	Stable.bStarted = true;
	Stable.Fighters.Add(Comes);

	GameInstance->AdoptYard(Stable);

	SetMark(Mark, 1);

	// the body that stood there is the body that follows
	AGutFighter* Body = People[Person];

	People[Person] = nullptr;
	this->Led.RemoveAll([Person](const FTownLed& One) { return One.Person == Person; });

	TakeInTow(Body, Stable.Fighters.Num() - 1, INDEX_NONE, {}, 0.4f);

	UE_LOG(LogTownStory, Log, TEXT("Story: %s comes away behind the player (%s)"), *Who.Name, *Mark.ToString());

	return true;
}

const FTownMissionLot* ATownGameMode::FindMissionLot(const FName& Mark) const
{
	if (Mark.IsNone() || !StoryData)
	{
		return nullptr;
	}

	for (const FTownMission& Mission : StoryData->Missions)
	{
		if (const FTownMissionLot* Lot = Mission.Lots.FindByPredicate([&Mark](const FTownMissionLot& One) { return One.Mark == Mark; }))
		{
			return Lot;
		}
	}

	return nullptr;
}

void ATownGameMode::UpdateSoundsDue()
{
	const float Now = GetWorld()->GetTimeSeconds();

	for (int32 i = SoundsDue.Num() - 1; i >= 0; --i)
	{
		if (SoundsDue[i].Value <= Now)
		{
			if (UGutSoundSubsystem* Sounds = UGutSoundSubsystem::Get(this))
			{
				Sounds->Play(SoundsDue[i].Key, GetWalker() ? GetWalker()->GetActorLocation() : FVector::ZeroVector);
			}

			UE_LOG(LogTownStory, Log, TEXT("Story: sounded: %s"), *SoundsDue[i].Key.ToString());

			SoundsDue.RemoveAt(i);
		}
	}
}

void ATownGameMode::WriteLog(const FString& Words)
{
	UGutGameInstance* GameInstance = GetGutGameInstance();

	if (!GameInstance || Words.IsEmpty())
	{
		return;
	}

	GameInstance->Story.Journal.Add(GameInstance->GetDay() > 0 ? FString::Printf(TEXT("Day %d. %s"), GameInstance->GetDay(), *Words) : Words);

	UE_LOG(LogTownStory, Log, TEXT("Story: written down: %s"), *Words);
}

FString ATownGameMode::GetStandingWord(int32 Standing)
{
	return Standing <= -50 ? TEXT("hunted by them") : Standing <= -20 ? TEXT("cold: no work, and prices up") : Standing < 10 ? TEXT("nobody to them") : Standing < 20 ? TEXT("known to them")
		: Standing < 40 ? TEXT("trusted with work") : TEXT("one of theirs");
}

void ATownGameMode::GetMissionTally(const FTownMission& Mission, TArray<FString>& OutWords, TArray<bool>& OutDone) const
{
	OutWords.Reset();
	OutDone.Reset();

	for (const FTownMissionTally& One : Mission.Tally)
	{
		if (!One.Count.IsNone() && One.Of > 0)
		{
			const int32 Got = FMath::Clamp(GetMark(One.Count), 0, One.Of);

			OutWords.Add(FString::Printf(TEXT("%s: %d of %d"), *One.Words, Got, One.Of));
			OutDone.Add(Got >= One.Of);
		}
		else
		{
			OutWords.Add(One.Words);
			OutDone.Add(Holds(One.When));
		}
	}
}

void ATownGameMode::GetWorkInHand(TArray<const FTownMission*>& OutWork) const
{
	OutWork.Reset();

	if (!StoryData)
	{
		return;
	}

	for (const FTownMission& Mission : StoryData->Missions)
	{
		if (const int32 Stands = GetMark(Mission.Key); Stands > 0 && Stands < TownStory::Ended)
		{
			OutWork.Insert(&Mission, 0);
		}
	}
}

int32 ATownGameMode::GetDay() const
{
	const UGutGameInstance* GameInstance = GetGutGameInstance();

	// (for whoever keeps a yard, and for whoever has lived a day without one)
	return (GameInstance && (GameInstance->Stable.bStarted || GameInstance->Story.Marks.FindRef(FName("days.alone")) > 0)) ? GameInstance->GetDay() : 0;
}

FString ATownGameMode::GetMissionStep(const FTownMission& Mission) const
{
	const int32 Stands = GetMark(Mission.Key);

	if (Stands <= 0)
	{
		return FString();
	}

	const FTownMissionStep* Shown = nullptr;

	for (const FTownMissionStep& Step : Mission.Steps)
	{
		if (Step.At <= Stands && (!Shown || Step.At >= Shown->At))
		{
			Shown = &Step;
		}
	}

	return Shown ? Shown->Words : FString();
}

bool ATownGameMode::IsPresent(int32 Person) const
{
	return PlaceData && PlaceData->People.IsValidIndex(Person) && Holds(PlaceData->People[Person].When);
}

bool ATownGameMode::WalkPerson(int32 Person, const FName& Way, bool bGoes)
{
	if (!PlaceData || !PlaceData->People.IsValidIndex(Person) || !People.IsValidIndex(Person) || !People[Person])
	{
		return false;
	}

	const FTownPerson& Who = PlaceData->People[Person];
	const FTownWay* Along = Who.FindWay(Way);

	if (!Along || Along->Points.IsEmpty())
	{
		return false;
	}

	FTownLed Walk;
	Walk.Person = Person;
	Walk.Way = Along->Points;
	Walk.Facing = Along->Facing;
	Walk.bGoes = bGoes;

	// the way in begins where they were stood, and ends where the place has them stand
	if (Way == TownStoryWords::WayIn)
	{
		Walk.Way.RemoveAt(0);
		Walk.Way.Add(Who.Place);
		Walk.Facing = Who.Facing;
	}

	// they are walked, and not moved about by whatever moves a fighter
	People[Person]->GetCharacterMovement()->DisableMovement();

	Led.RemoveAll([Person](const FTownLed& One) { return One.Person == Person; });
	Led.Add(MoveTemp(Walk));

	UE_LOG(LogTownStory, Log, TEXT("Story: %s walks %s"), *Who.Name, *Way.ToString());

	return true;
}

void ATownGameMode::RefreshPresent()
{
	// not before everybody the place begins with has been stood: they are stood one to a frame
	if (!bSettled || !PlaceData)
	{
		return;
	}

	for (int32 i = 0; i < PlaceData->People.Num() && i < People.Num(); ++i)
	{
		const FTownPerson& Who = PlaceData->People[i];

		if (Who.When.IsEmpty())
		{
			continue;
		}

		const bool bHere = IsPresent(i);
		FTownLed* Walking = Led.FindByPredicate([i](const FTownLed& One) { return One.Person == i; });

		if (bHere && !People[i])
		{
			// come to be here while the player is: in by their way in, if they have one
			const FTownWay* In = Who.FindWay(TownStoryWords::WayIn);

			People[i] = StandPerson(i, (In && !In->Points.IsEmpty()) ? &In->Points[0] : nullptr);

			if (People[i] && In && In->Points.Num() > 0)
			{
				WalkPerson(i, TownStoryWords::WayIn, false);
			}

			// (seen whole from the first: somebody not yet ready is grey squares, or worse)
			UGutGameInstance::FinishPreparing(*Who.Name);

			UE_LOG(LogTownStory, Log, TEXT("Story: %s is in the place now"), *Who.Name);
		}
		else if (!bHere && People[i])
		{
			if (Walking && Walking->bGoes)
			{
				continue;
			}

			if (Walking)
			{
				// already on their way somewhere: they are gone when they get there
				Walking->bGoes = true;
			}
			else if (!WalkPerson(i, TownStoryWords::WayOut, true))
			{
				People[i]->Destroy();
				People[i] = nullptr;
			}

			UE_LOG(LogTownStory, Log, TEXT("Story: %s is in the place no longer"), *Who.Name);
		}
	}
}

TArray<int32> ATownGameMode::GetShownAnswers(const FTownLine& Line) const
{
	TArray<int32> Shown;

	for (int32 i = 0; i < Line.Answers.Num(); ++i)
	{
		if (!Holds(Line.Answers[i].When))
		{
			continue;
		}

		// "Something else." is there only while they have something else to begin with
		if (Line.Answers[i].bOther)
		{
			if (!PlaceData || !PlaceData->People.IsValidIndex(TalkingTo))
			{
				continue;
			}

			const TArray<FTownLine>& Lines = PlaceData->People[TalkingTo].Lines;
			const int32 This = (&Line >= Lines.GetData() && &Line < Lines.GetData() + Lines.Num()) ? static_cast<int32>(&Line - Lines.GetData()) : INDEX_NONE;

			TArray<int32> Passed = TalkPassed;
			Passed.AddUnique(This);

			if (This == INDEX_NONE || FindOpening(TalkingTo, Passed) == INDEX_NONE)
			{
				continue;
			}
		}

		Shown.Add(i);
	}

	return Shown;
}

bool ATownGameMode::IsSwitch(const FTownLine& Line) const
{
	const TArray<int32> Shown = GetShownAnswers(Line);

	return !Shown.IsEmpty() && !Shown.ContainsByPredicate([&Line](int32 Which) { return !Line.Answers[Which].Words.IsEmpty(); });
}

int32 ATownGameMode::GetOpeningLine(int32 Person) const
{
	const int32 Found = FindOpening(Person, TArray<int32>());

	return Found == INDEX_NONE ? 0 : Found;
}

int32 ATownGameMode::FindOpening(int32 Person, const TArray<int32>& Passed) const
{
	if (!PlaceData || !PlaceData->People.IsValidIndex(Person))
	{
		return INDEX_NONE;
	}

	const TArray<FTownLine>& Lines = PlaceData->People[Person].Lines;

	// What is about work in hand before what is not; and of each, the last whose time it is: what was added later is
	// about what happened later.
	const auto InHand = [this](const FTownLine& Line)
	{
		const int32 Stands = Line.Work.IsNone() ? 0 : GetMark(Line.Work);

		return Stands > 0 && Stands < TownStory::Ended;
	};

	for (const bool bFirst : { true, false })
	{
		for (int32 i = Lines.Num() - 1; i >= 0; --i)
		{
			if (!Lines[i].bOpens || InHand(Lines[i]) != bFirst || Passed.Contains(i) || !Holds(Lines[i].When))
			{
				continue;
			}

			// A talk that has already begun somewhere goes on only to what is worth going on to: other work in hand, or
			// something that can be answered. What somebody says in passing when they have nothing for the player ("Not
			// tonight.") is not said after what they did have.
			if (!bFirst && !Passed.IsEmpty() && !Lines[i].Answers.ContainsByPredicate([this](const FTownAnswer& Answer) { return !Answer.bOther && !Answer.Words.IsEmpty() && Holds(Answer.When); }))
			{
				continue;
			}

			return i;
		}
	}

	// And failing any of those, what they always say, if that is something to be answered (a lender's book, a stall):
	// unless that is where the talk has been already. Somebody whose first line is only a greeting has nothing else.
	// (their first line is worth going on to only if something can be said back to it now: an answer that asks after
	// work is there only while there is the work)
	const bool bAnswered = !Lines.IsEmpty() && Lines[0].Answers.ContainsByPredicate([this](const FTownAnswer& Answer)
	{
		return !Answer.bOther && !Answer.Words.IsEmpty() && Holds(Answer.When);
	});

	return (Lines.IsEmpty() || Passed.Contains(0) || Lines[0].bOpens || !bAnswered) ? INDEX_NONE : 0;
}

void ATownGameMode::DoTalkLine()
{
	if (!IsTalking() || (TalkingTo == DonePerson && TalkLine == DoneLine))
	{
		return;
	}

	DonePerson = TalkingTo;
	DoneLine = TalkLine;

	const TArray<FTownLine>& Lines = PlaceData->People[TalkingTo].Lines;

	if (!Lines.IsValidIndex(TalkLine) || (Lines[TalkLine].Does.IsEmpty() && Lines[TalkLine].Log.IsEmpty()))
	{
		return;
	}

	// copied: what it does may be the end of whoever says it
	const FString Does = Lines[TalkLine].Does;
	const FString Log = Lines[TalkLine].Log;

	const FString Came = Apply(Does);

	WriteLog(Log);

	if (!Came.IsEmpty())
	{
		TalkTold = TalkTold.IsEmpty() ? Came : TalkTold + TEXT("  ·  ") + Came;
		TalkToldLine = TalkLine;
	}

	if (UGutGameInstance* GameInstance = GetGutGameInstance())
	{
		GameInstance->SaveRun();
	}
}

void ATownGameMode::BeginEnding(const FName& Key)
{
	const FTownEnding* Ending = StoryData ? StoryData->Endings.FindByPredicate([&Key](const FTownEnding& One) { return One.Key == Key; }) : nullptr;

	if (!Ending)
	{
		UE_LOG(LogTownStory, Warning, TEXT("Story: there is no ending \"%s\" to tell"), *Key.ToString());
		return;
	}

	EndingCards.Reset();

	for (const FTownEndingCard& Card : Ending->Cards)
	{
		if (Holds(Card.When))
		{
			EndingCards.Add(Card.Words);
		}
	}

	EndingCards.Add(FString::Printf(TEXT("THE END\n\n%s"), *Ending->Title));

	EndingCard = 0;
	EndingTurned = GetWorld()->GetTimeSeconds();

	SetMark(FName("ended"), 1);
	SetMark(FName(*(FString(TEXT("ended.")) + Key.ToString())), 1);

	// nobody walks about while it is told
	if (APlayerController* Eyes = GetWorld()->GetFirstPlayerController())
	{
		Eyes->SetIgnoreMoveInput(true);
	}

	UE_LOG(LogTownStory, Log, TEXT("Story: the ending \"%s\" (%s), in %d cards"), *Key.ToString(), *Ending->Title, EndingCards.Num());

	for (const FString& Card : EndingCards)
	{
		UE_LOG(LogTownStory, Log, TEXT("Story: ending card: %s"), *Card.Replace(TEXT("\n"), TEXT(" / ")));
	}
}

float ATownGameMode::GetEndingCardTime() const
{
	return GetWorld() ? GetWorld()->GetTimeSeconds() - EndingTurned : 0.0f;
}

void ATownGameMode::NextEndingCard()
{
	if (!IsEnding())
	{
		return;
	}

	++EndingCard;
	EndingTurned = GetWorld()->GetTimeSeconds();

	if (!IsEnding())
	{
		EndingCards.Reset();
		EndingCard = INDEX_NONE;

		if (APlayerController* Eyes = GetWorld()->GetFirstPlayerController())
		{
			Eyes->SetIgnoreMoveInput(false);
		}

		ShowNotice(TEXT("That is how it ended. There is no way back from it: but this game is kept, and the town stands as it stood."));
	}
}

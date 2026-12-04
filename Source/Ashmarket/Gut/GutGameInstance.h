// Ashmarket prototype: the Gut.

#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "GameFramework/SaveGame.h"
#include "GutRosterTypes.h"
#include "GutTypes.h"
#include "GutStableTypes.h"
#include "GutWindowTypes.h"
#include "TownStoryTypes.h"
#include "GutGameInstance.generated.h"

class UGutLadderData;

/** How far the player has got up the ladder, and what it is carrying */
USTRUCT(BlueprintType)
struct FGutLadderState
{
	GENERATED_BODY()

	/** The rank the player is fighting at, from zero: each rank is a ladder of its own, reached through the one before */
	UPROPERTY(BlueprintReadOnly, Category="Ladder")
	int32 Rank = 0;

	/** The fight of this rank the player is on, from zero */
	UPROPERTY(BlueprintReadOnly, Category="Ladder")
	int32 Rung = 0;

	/** Water in hand. Below zero it is owed to the pit boss on the slate. */
	UPROPERTY(BlueprintReadOnly, Category="Ladder")
	float Water = 0.0f;

	/** What the player owes the pit boss from the bill at the gate. Paid down out of later purses. */
	UPROPERTY(BlueprintReadOnly, Category="Ladder")
	float Debt = 0.0f;

	/** Cage fame. Goes up with every win, and faster for giving the crowd the finish it called for. */
	UPROPERTY(BlueprintReadOnly, Category="Ladder")
	int32 Name = 0;

	/** If true the player has eaten since its last fight: its wind comes back faster in the next. Gone when that fight is over. */
	UPROPERTY(BlueprintReadOnly, Category="Ladder")
	bool bFed = false;

	/** If true the player has had tea since its last fight: its wind starts coming back sooner in the next. Gone when that fight is over. */
	UPROPERTY(BlueprintReadOnly, Category="Ladder")
	bool bSteadied = false;

	/** If true the limb health below was carried out of an earlier fight. If false the player is whole. */
	UPROPERTY(BlueprintReadOnly, Category="Ladder")
	bool bInjuriesCarried = false;

	/** Damage each limb can still take, indexed by EGutLimb. Zero means crippled. */
	UPROPERTY()
	float LimbHealth[GutNumLimbs] = { 0.0f, 0.0f, 0.0f, 0.0f };

	/** The armor the player owns and wears, by the name of each piece's asset */
	UPROPERTY(BlueprintReadOnly, Category="Ladder")
	TArray<FName> Armor;

	/** Purses won in this rank so far */
	UPROPERTY(BlueprintReadOnly, Category="Ladder")
	float Purses = 0.0f;

	/** What the betting window has paid out in this rank, less what was staked there */
	UPROPERTY(BlueprintReadOnly, Category="Ladder")
	float BettingNet = 0.0f;

	/** Paid in this rank on top of purses: by the crowd for the finish it called for, by sponsors, and from the gate */
	UPROPERTY(BlueprintReadOnly, Category="Ladder")
	float Extras = 0.0f;

	/** Water spent in this rank on the cutter and on armor */
	UPROPERTY(BlueprintReadOnly, Category="Ladder")
	float PatchSpend = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category="Ladder")
	float ArmorSpend = 0.0f;

	/** Taken out of this rank's purses against the debt */
	UPROPERTY(BlueprintReadOnly, Category="Ladder")
	float DebtPaid = 0.0f;

	/** If true the last fight of this rank is over and the player is at the gate */
	UPROPERTY(BlueprintReadOnly, Category="Ladder")
	bool bFinished = false;

	/** How far gone the player is on each of the two things it can take before a fight, from 0 to 1, by EGutDrug */
	UPROPERTY()
	float Habit[2] = { 0.0f, 0.0f };

	/** Which of them it has taken for the fight it is on */
	UPROPERTY()
	bool bDustTaken = false;

	UPROPERTY()
	bool bHushTaken = false;

	bool IsTaken(int32 Which) const { return Which == 0 ? bDustTaken : bHushTaken; }

	void SetTaken(int32 Which, bool bTaken) { (Which == 0 ? bDustTaken : bHushTaken) = bTaken; }

	/** Health lost for good to Dust taken on top of a full habit */
	UPROPERTY(BlueprintReadOnly, Category="Ladder")
	float HeartDamage = 0.0f;

	/** If true the last opponent spared the player */
	UPROPERTY(BlueprintReadOnly, Category="Ladder")
	bool bSpared = false;
};

/** What the player has set that belongs to no run, as it is written to disk */
UCLASS()
class UGutSettingsSave : public USaveGame
{
	GENERATED_BODY()

public:

	UPROPERTY()
	int32 Loudness = 3;

	UPROPERTY()
	int32 Speech = 0;

	/** Which of the saved games was being played when the game was last shut: see UGutGameInstance::Game */
	UPROPERTY()
	int32 Game = 0;
};

/**
 *  One line of Mother Ledger's book against the player: something lent, something paid, something kept back at the
 *  window. The note in the bag shows them one under another, so that what is owed can be followed back to where it
 *  came from ("I need to see what I borrowed and what I owe and what I paid back", 25 November).
 */
USTRUCT(BlueprintType)
struct FGutDebtLine
{
	GENERATED_BODY()

	/** The day it was written */
	UPROPERTY()
	int32 Day = 0;

	/** What it was: "lent at her table" */
	UPROPERTY()
	FString What;

	/** Water that changed hands: to the player if over nought, from the player if under */
	UPROPERTY()
	float Counted = 0.0f;

	/** What it did to what is owed: more if over nought, less if under */
	UPROPERTY()
	float Written = 0.0f;

	/** What was owed when it had been written */
	UPROPERTY()
	float After = 0.0f;
};

/** So many of one thing, carried in the player's bag: bought at a stall, and used when the player chooses */
USTRUCT(BlueprintType)
struct FGutBagItem
{
	GENERATED_BODY()

	/** What it is, by the name the town's goods have it under */
	UPROPERTY(BlueprintReadOnly, Category="Bag")
	FName Good;

	UPROPERTY(BlueprintReadOnly, Category="Bag")
	int32 Count = 0;
};

/** A run up the ladder, as it is written to disk */
UCLASS()
class UGutSaveGame : public USaveGame
{
	GENERATED_BODY()

public:

	UPROPERTY()
	FGutLadderState Ladder;

	/** Whether there is a ladder run at all, and the gambler's and the owner's runs, each kept whether or not it is the one being played */
	UPROPERTY()
	bool bLadderStarted = true;

	UPROPERTY()
	FGutWindowState Window;

	UPROPERTY()
	FGutStableState Stable;

	/** What the player carries, whichever of those it is being */
	UPROPERTY()
	TArray<FGutBagItem> Bag;

	/** Who in the cage is dead, who has come in since, and what each has won: the same for all three */
	UPROPERTY()
	FGutRosterState Roster;

	/** What has been picked up in the town and is not lying there any more: the place's name, a colon, and which of its finds */
	UPROPERTY()
	TArray<FName> Found;

	/** The one purse, and whether there is one yet: see UGutGameInstance::ShareWater */
	UPROPERTY()
	float Purse = 0.0f;

	UPROPERTY()
	bool bOnePurse = false;

	/** What the town knows of the player: how it stands with each of its powers, the work it has taken and how each piece came out */
	UPROPERTY()
	FTownStoryState Story;

	/** The player's own body: see FGutNeeds */
	UPROPERTY()
	FGutNeeds Needs;

	/** Who at the Block went to somebody else today: see UGutGameInstance::BlockSold */
	UPROPERTY()
	TArray<int32> BlockSold;

	UPROPERTY()
	TArray<FString> BlockSoldTo;

	UPROPERTY()
	int32 BlockSoldDay = -1;

	UPROPERTY()
	TArray<FGutDebtLine> DebtBook;

	UPROPERTY()
	TArray<FGutBagItem> Rack;

	UPROPERTY()
	int32 BlockSoldSeed = 0;

	/** Which build of the game wrote this down (UGutGameInstance::SaveBuild). Nothing before build 23 says: 0 */
	UPROPERTY()
	int32 Build = 0;
};

/**
 *  Remembers what has to outlast a single fight: the cage level is loaded afresh for each one.
 *  That is how far up the ladder the player is, its water and its injuries, or that there is no ladder at all
 *  and the cage is being used for single fights.
 *
 *  It also keeps the run on disk, so that closing the game does not lose it. The run is written at the card before each fight
 *  and after each fight is paid out, and read back when the game starts. -GutNoSave on the command line switches that off,
 *  which every automated run does so that it cannot touch the player's own run.
 */
UCLASS()
class UGutGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:

	/**
	 *  If true the cage runs single fights with no ladder, no water and nothing carried over.
	 *  For trying things out, and for every test that is not about the ladder.
	 */
	UPROPERTY(BlueprintReadWrite, Category="Gut")
	bool bSandbox = false;

	/** If true the ladder has been started, and the state below is the player's. If false it is still blank. */
	UPROPERTY(BlueprintReadOnly, Category="Gut")
	bool bLadderStarted = false;

	/** A part of the story that is to be told when the next card comes up: set when a run is begun, and told once */
	EGutStory PendingStory = EGutStory::None;

	/** Where the player stands on the ladder now */
	UPROPERTY(BlueprintReadOnly, Category="Gut")
	FGutLadderState Ladder;

	/** Where the player stood when it came to the fight it is on, before the cutter and the betting window. A fight lost is fought again from here. */
	UPROPERTY(BlueprintReadOnly, Category="Gut")
	FGutLadderState LadderAtRungStart;

	/**
	 *  If true the player has come to the cage to bet, not to fight: it watches the fights on the night's bill from the wall,
	 *  with water on them, and whatever it has done to help one fighter lose.
	 */
	UPROPERTY(BlueprintReadWrite, Category="Gut")
	bool bWindow = false;

	/** Where the gambler stands */
	UPROPERTY(BlueprintReadOnly, Category="Gut")
	FGutWindowState Window;

	/** If true the player has come to the cage as an owner: it buys or signs fighters, trains them, and sends them in */
	UPROPERTY(BlueprintReadWrite, Category="Gut")
	bool bStable = false;

	/** Where the owner stands */
	UPROPERTY(BlueprintReadOnly, Category="Gut")
	FGutStableState Stable;

	/** What the player carries about the town: bought at its stalls, kept with the run */
	UPROPERTY(BlueprintReadOnly, Category="Gut")
	TArray<FGutBagItem> Bag;

	/** Who in the cage is dead, who has come in since, and what each has won, whichever way the player comes to it */
	UPROPERTY(BlueprintReadOnly, Category="Gut")
	FGutRosterState Roster;

	/**
	 *  What the town knows of the player: how it stands with each of its powers, the work it has taken, what became of
	 *  whoever it dealt with. Kept with the run. -GutStoryAfresh on the command line forgets it when the game opens.
	 */
	UPROPERTY(BlueprintReadOnly, Category="Gut")
	FTownStoryState Story;

	/** The player's own body: see FGutNeeds */
	UPROPERTY()
	FGutNeeds Needs;

	/** A card the town's story has posted at the Gut and that has not been fought: see FGutStoryCard */
	FGutStoryCard GetStoryCard() const;

	/** The story's card has been fought: 1 the player won it, 3 the player went down for the window */
	void SettleStoryCard(const FGutStoryCard& Card, int32 Out);

	/**
	 *  What a litre buys, against an ordinary day (numbers pass, "The Pump price"): 1 before the drought, 2 for its twelve
	 *  days, then a tenth less each day down to 1.3, or to 1 if the town has water besides the Pump's (the Meridian road
	 *  open, or the Guild's tank with its pump). Counter prices and what people fetch are divided by it.
	 */
	float GetPumpPrice() const;

	/**
	 *  What of somebody's price comes to the player who sells them at the Block: the Block keeps a fifth; a second caller
	 *  on the flatbed gives up a tenth; somebody with a seat, or the caller's concession, gives up nothing
	 *  (faction quests, C5: "no cut on the player's own lots").
	 */
	float GetSaleShare() const;

	/**
	 *  Who at the Block was bid for and went to somebody else: the lines of the day's book, who each went to, and the day
	 *  and the book they were of. Of no account on any other day. Kept apart from the stable, which somebody who has only
	 *  ever lost at the Block has not got.
	 */
	UPROPERTY()
	TArray<int32> BlockSold;

	/**
	 *  What the owner keeps on the rack in their yard: food and physic bought at the market, armor not on anybody. The
	 *  yard is where things are kept (25 November: "the yard is for what? ... food I store there?"). Whoever is sent in to
	 *  a fight from the yard eats and drinks off it first, if there is bread or tea on it.
	 */
	UPROPERTY()
	TArray<FGutBagItem> Rack;

	int32 GetRackCount(FName Good) const;
	void AddToRack(FName Good, int32 Count);

	/** Mother Ledger's book against the player, oldest first: see WriteDebt */
	UPROPERTY()
	TArray<FGutDebtLine> DebtBook;

	/** Writes a line in Mother Ledger's book: what it was, the water that changed hands, what it did to what is owed, and what is owed now */
	void WriteDebt(const FString& What, float Counted, float Written, float After);

	UPROPERTY()
	TArray<FString> BlockSoldTo;

	int32 BlockSoldDay = -1;
	int32 BlockSoldSeed = 0;

	/** How many of something are in the bag, and puts so many more in it, or takes them out */
	int32 GetBagCount(FName Good) const;
	void AddToBag(FName Good, int32 Count);

	/**
	 *  If true the player is standing outside, choosing how to come in: to fight, to own or to bet.
	 *  And if it came in that way, the cards have a way back out to here.
	 */
	UPROPERTY(BlueprintReadWrite, Category="Gut")
	bool bAtDoor = false;

	UPROPERTY(BlueprintReadWrite, Category="Gut")
	bool bCameByDoor = false;

	/**
	 *  The street outside the cage, as a place to walk in: the level that "out to the street" opens. With none, or where
	 *  IsStreetOpen() says no, the street is the card with the ways in on it that it was before there was a place.
	 */
	UPROPERTY(BlueprintReadWrite, Category="Gut")
	FName StreetLevel = FName("/Game/Town/Lvl_PoolStreet");

	/** The place in the town where the lender sits at her table. Where it has been built, nobody is lent to at the window. */
	UPROPERTY(BlueprintReadWrite, Category="Gut")
	FName LenderLevel = FName("/Game/Town/Lvl_BlockSquare");

	/** Set by a test to have the street as a place, or as the card, whatever it would otherwise be */
	TOptional<bool> bStreetForced;

	/**
	 *  The place in the town the player was last in, which is where the cage's way out leads: its level, and where in it the
	 *  player was standing and looking when it left. With none, the cage's way out leads to StreetLevel.
	 */
	FName TownLevel;
	TOptional<FTransform> TownStood;

	/** Which of the next place's ways in the player is arriving by, when it has walked there from another place */
	FName TownArrive;

	/** If true the owner has come to the cage by the Block's clerk, and the first thing it is shown is who is for sale */
	bool bStableAtBlock = false;

	/** True if the cage is to open, as an owner's, on the pit boss's bill: come to by the hatch in a yard that is walked about in */
	bool bStableAtBill = false;

	/**
	 *  True if the owner came into the cage by the hatch of a yard that is walked about in. The cage's own yard card is then
	 *  never shown: wherever it would be (a fight over, the bill backed out of, a body seen to), the player is stood back in
	 *  the yard itself. He was shown the old card after a fight, took "out with both", and was put in the yard with nobody.
	 */
	bool bStableFromYard = false;

	/** How loud the game is, in thirds: 3 is as it was mixed, 0 is silent. Set from the menu that stops the game, and kept between sittings. */
	UPROPERTY(BlueprintReadWrite, Category="Gut")
	int32 Loudness = 3;

	/**
	 *  How what people say reaches the player: 0 is heard and written, 1 is written only, 2 is heard, with only what the
	 *  player can say back written. Set from the menu that stops the game, and kept between sittings with the loudness.
	 *  Somebody whose line has no recording is always written.
	 */
	UPROPERTY(BlueprintReadWrite, Category="Gut")
	int32 Speech = 0;

	bool HearsSpeech() const { return Speech != 1; }

	/**
	 *  The street's camera, locked: it stays as high and as steep as it was when it was locked, in every place, and only
	 *  turns. Kept here so that it is the same from one place to the next.
	 */
	bool bCameraLocked = false;
	float CameraLockedPitch = -6.0f;
	bool ReadsSpeech() const { return Speech != 2; }

	/** If true the run is kept on disk */
	UPROPERTY(BlueprintReadWrite, Category="Gut")
	bool bSaveEnabled = true;

	/**
	 *  Whether a game may be read from disk or written to it now. Not while tests are being run under the player's own
	 *  names: a test run from the editor's own window, with no -GutNoSave on its command line, played on the player's
	 *  games and wrote them (the audit of 30 November, I). A test that tries saving does it under a name of its own.
	 */
	bool MayWrite() const { return bSaveEnabled && !(GIsAutomationTesting && GameSlotStem == TEXT("GutRun")); }

	/** Name of the save the run is kept in */
	UPROPERTY(BlueprintReadWrite, Category="Gut")
	FString SaveSlotName = TEXT("GutRun");

	/** True once the game on disk in this slot is known to load: it was loaded, or was written whole here. Only then is it kept as the last good one when the next is written. */
	bool bDiskGameGood = false;

	/**
	 *  This build of the game, as a saved game says it. A game written down by a later build than the one running (an
	 *  older frozen copy started on the same folder of games) is played, and never written over: the older copy would
	 *  drop whatever it does not know of. Raise it with each build that adds to what a game keeps.
	 */
	static constexpr int32 SaveBuild = 23;

	/**
	 *  The day it is in the town. Somebody with people in a yard has their days from the yard (Stable.Day: a fighter
	 *  sent in, a day's training or hiring out, a day sat out, with feed and wages falling due). Somebody who keeps nobody
	 *  has theirs from fighting in the cage themselves and from sleeping, counted in the story's mark "days.alone". The
	 *  two are added, so that the first yard somebody starts does not turn the day back. (Until 4 December only the
	 *  yard's days were days: for somebody who had never owned anybody tomorrow never came, and nothing in the town that
	 *  waits on a day ever happened.)
	 */
	int32 GetDay() const { return Stable.Day + Story.Marks.FindRef(FName("days.alone")); }

	/**
	 *  How many of the town's marks say that something has been done there: every mark but the count of days lived
	 *  alone, which a fight in the cage raises too. (Counted with the rest, a fighter who began the ladder again with
	 *  nothing else in hand had the run kept on disk where it is meant to be forgotten: Ashmarket.Gut.Ranks.)
	 */
	static int32 CountTownMarks(const FTownStoryState& Of) { return Of.Marks.Num() - (Of.Marks.Contains(FName("days.alone")) ? 1 : 0); }

	/**
	 *  A yard that was nobody's becomes the player's: a first lot bought, somebody taken, somebody led. The town hands
	 *  somebody with no yard the state they would begin one with (ATownGameMode::GetOwnerState), and its day is the day
	 *  they have lived to, days alone and all: so once it is theirs those days are in the yard's count, and are not
	 *  counted a second time. (In build 28 they were: the day leapt on by as many nights as had been slept.)
	 */
	void AdoptYard(const FGutStableState& Yard)
	{
		const bool bWasNobodys = !Stable.bStarted;

		Stable = Yard;

		if (bWasNobodys)
		{
			Story.Marks.Remove(FName("days.alone"));
		}
	}

	/** A day goes by for somebody who keeps nobody in a yard: a fight of their own, or a night's sleep */
	void PassDayAlone()
	{
		// (a yard that has been begun and stands empty takes the day into its own count, so that its book of hands for
		// hire and the Block's book turn over with it; nothing is due, since nobody is fed)
		if (Stable.bStarted)
		{
			++Stable.Day;
			Stable.BoughtToday.Reset();
		}
		else
		{
			Story.Marks.FindOrAdd(FName("days.alone"))++;
		}
	}

	/** The build that wrote the game in hand (0: before build 23, or a new game), and whether that is later than this one */
	int32 GameBuild = 0;
	bool bGameIsNewer = false;

	/**
	 *  Several games, each kept apart ("add a way to save - multiple games", 26 November). There are GameCount places
	 *  for one; Game is the one being played, and the game comes back to it the next time it is started. The first is
	 *  the game there was before there were several. A game is written down as it is played, as it always was: there
	 *  is nothing to do to save one, and playing another does not touch it.
	 */
	static constexpr int32 GameCount = 4;

	int32 Game = 0;

	/** Where a game is kept */
	/**
	 *  If false the player's body brings nothing to a fight and takes nothing from one (FGutNeeds): -GutNoNeeds, which
	 *  the tests are run with, so that a fight is the same fight whatever was fought before it.
	 */
	bool bNeedsOn = true;

	FString GetGameSlot(int32 Which) const { return Which <= 0 ? GameSlotStem : FString::Printf(TEXT("%s%d"), *GameSlotStem, Which + 1); }

	/** What the kept games are called on disk. A test gives them another name, so that nobody's own games are touched. */
	FString GameSlotStem = TEXT("GutRun");

	/** A game in a line, for choosing between them: the day, the water, who is in the yard, what is owed. Empty if nothing is kept there. */
	FString DescribeGame(int32 Which) const;

	/**
	 *  Writes the game being played down, puts it away, and takes up another: as it was left, or new if nothing is
	 *  kept there. The town is then opened from its beginning by whoever asked (see ATownGameMode).
	 */
	void PlayGame(int32 Which);

	/** Throws a kept game away for good. If it is the one being played, that game begins again from nothing. */
	void ForgetGame(int32 Which);

	/** Everything that makes a game, as it is before anything has happened */
	void ClearRun();

	/** Name of the save the player's own settings are kept in */
	UPROPERTY(BlueprintReadWrite, Category="Gut")
	FString SettingsSlotName = TEXT("GutSettings");

public:

	/** Writes how loud the game is where it is found the next time the game is opened */
	void KeepLoudness() const;

	/**
	 *  True if leaving the cage for the street goes to the street's own level. Not while the automated tests and the
	 *  simulations are running, which were written for a cage that only ever opens itself again, unless one of them asks.
	 */
	bool IsStreetOpen() const;

	/**
	 *  Has killed the Champion, and was not spared: a tenth of the Gut is theirs for as long as they live (the mark
	 *  "champion": 12 L a day, by a rule of the town's story), and the ladder has nothing more to ask of them. They go
	 *  out to the street from the gate, and are not sold into the pool again. (for-review/design/numbers-pass.md, 8.
	 *  Until 4 December the cage said "a piece of it is yours now" and sent whoever heard it back to the foot of the ladder.)
	 */
	bool IsChampion() const { return Story.Marks.FindRef(FName("champion")) != 0; }

	/** Returns true if the lender is somebody the player can walk to: then she lends at her table, and not unasked at the window */
	bool IsLenderInTown() const;

	/** Leaves for the street's own level. The run is written down first. */
	void GoToStreet(const UObject* WorldContext);

	/** True from the moment the street is asked for until a level has begun: the cage's screens are not drawn while it is */
	bool bGoingToStreet = false;

	/** The last day the player was out in the town on, for telling them when one has gone by. Not saved: the first place opened is not news. */
	int32 DaySeen = 0;

	/** Somebody being taken, if somebody is: see FGutTaking. Not saved: a game shut in the middle of it never began it. */
	UPROPERTY()
	FGutTaking Taking;

	/** Applies how loud the game is to whatever world this is */
	void ApplyLoudness(const UObject* WorldContext) const;

	/** Reads the run back from disk, if there is one */
	virtual void Init() override;

	/**
	 *  Waits until everything that has been loaded is ready to be looked at. The game is played uncooked: a texture, a
	 *  shader, a body's mesh or the binding of its hair is made ready in the background after whatever uses it is
	 *  loaded, and until then the engine draws a stand-in: grey squares for a texture, its own bright green for a decal,
	 *  a beard's cards flung out from the body. All of those were seen on 25 November, on a machine that was busy
	 *  building at the time ("still some artifacts"; "what is this - why did it freeze"). So a place is not shown, and a
	 *  fight not begun, until nothing is left to make ready. Nothing to wait for costs nothing.
	 */
	static void FinishPreparing(const TCHAR* Where);

	/**
	 *  Buys the fighter a piece of armor from what a rank sells, to be worn in place of whatever it had on that part of
	 *  the body. Credit is how far into the red whoever is selling lets it go. Returns false if the piece is already
	 *  worn or there is not the water for it. Whoever calls this says where it can be done: the cage at its card, the
	 *  armorers at their counter.
	 */
	bool BuyArmor(const UGutLadderData* Rank, int32 ShopIndex, float Credit, float Asked = -1.0f);

	/** Puts the player back at the foot of the ladder, whole, with the given water, and forgets the run on disk */
	UFUNCTION(BlueprintCallable, Category="Gut")
	void ResetLadder(float StartingWater);

	/**
	 *  One purse. The player is one person and holds one lot of water, whichever way they come to the cage: as a fighter,
	 *  to bet, or as an owner. (Until 21 November there were three purses that never mixed, and Vincent could not buy
	 *  anybody with a fighter's winnings in hand, or tell why.)
	 *
	 *  The rules of each way still keep their own figure and are left as they were written. This is what makes the three
	 *  one: whatever any of them has gained or spent since it was last called is put on the purse, and all three are set
	 *  to the purse. It is called all the time in the town and whenever the run is written down.
	 *  -GutThreePurses on the command line leaves the three apart, as they were.
	 */
	void ShareWater();

	/** True if the player holds one purse: after the first time Share Water has run */
	bool IsOnePurse() const { return bOnePurse; }

	/** What the player holds, where there is one purse */
	float GetPurse() const { return Purse; }

	/**
	 *  What somebody who starts one of the three ways comes to it with: the way's own starting water where the three are
	 *  kept apart, and what they already hold where there is one purse.
	 */
	float GetStartingWater(float Own) const { return bOnePurse ? Purse : Own; }

	/** What a new player holds before they have been anywhere, where there is one purse */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Gut", meta=(ClampMin=0))
	float FirstWater = 40.0f;

	/** What has been picked up in the town and is not lying there any more: the place's name, a colon, and which of its finds */
	UPROPERTY(BlueprintReadOnly, Category="Gut")
	TArray<FName> Found;

	/** Lets Share Water run under the automation tests, which otherwise keep the three purses their rules were tested with */
	bool bSharesWaterInTests = false;

	/** Forgets the purse: the three are apart again until Share Water next runs. For tests. */
	void ForgetPurse() { bOnePurse = false; bPurseSeen = false; Purse = 0.0f; }

	/** Writes the run to disk as the player came to the fight it is on. Returns false if saving is off or failed. */
	UFUNCTION(BlueprintCallable, Category="Gut")
	bool SaveRun();

protected:

	/** The one purse: what the player holds */
	float Purse = 0.0f;
	bool bOnePurse = false;

	/** What each way's own figure stood at when Share Water last ran (fighter, bettor, owner), and whether that is known in this sitting */
	float PurseSeen[3] = { 0.0f, 0.0f, 0.0f };
	bool bPurseSeen = false;

public:


	/** Reads the run from disk. Returns false if saving is off or there is nothing there. */
	UFUNCTION(BlueprintCallable, Category="Gut")
	bool LoadRun();

	/** Returns true if there is a run on disk */
	UFUNCTION(BlueprintPure, Category="Gut")
	bool HasSavedRun() const;
};

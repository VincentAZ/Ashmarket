// Ashmarket: the town outside the cage.

#include "TownHUD.h"
#include "GutGameInstance.h"

#if WITH_EDITOR
#include "TextureCompiler.h"
#endif
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GutFighter.h"
#include "GutStableTypes.h"
#include "GutWeaponData.h"
#include "Engine/World.h"
#include "TownGameMode.h"

void ATownHUD::DrawHUD()
{
	// none of the cage's screens: only what every HUD does, and then the street's own
	AHUD::DrawHUD();

	const ATownGameMode* Town = GetWorld()->GetAuthGameMode<ATownGameMode>();

	if (!Canvas || !Town)
	{
		return;
	}
	SetViewportScale();

	// Until everybody has been stood where they stand (a frame each, and their clothes a few more to hang), the place is
	// not shown: only its name. For a few seconds at most: a place that never comes to be settled is not left dark.
	if (!Town->IsShown() && GetWorld()->GetTimeSeconds() < 12.0f)
	{
		DrawRect(FLinearColor::Black, 0.0f, 0.0f, Canvas->SizeX, Canvas->SizeY);

		if (const UTownPlaceData* Place = Town->GetPlace())
		{
			DrawLabelAtScreen(Place->Name, Canvas->SizeX * 0.5f, Canvas->SizeY * 0.47f, 26, GutHUDColors::DimText, true);

			// a day gone by since the player was last out in the town is said here, where nothing else is
			if (Town->IsDayNew())
			{
				DrawLabelAtScreen(FString::Printf(TEXT("DAY %d"), Town->GetDay()), Canvas->SizeX * 0.5f, Canvas->SizeY * 0.47f - (64.0f * UIScale), 44, GutHUDColors::Warning, true);
				DrawLabelAtScreen(TEXT("A day has gone by."), Canvas->SizeX * 0.5f, Canvas->SizeY * 0.47f + (40.0f * UIScale), 20, GutHUDColors::DimText, true);
			}
		}

		return;
	}

	if (!Town->IsSettled())
	{
		return;
	}

	// An ending: the screen dark, and one card of it, until the player turns it. Over everything, but not over the menu.
	if (Town->IsEnding() && !Town->IsStopped())
	{
		DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 1.0f), 0.0f, 0.0f, Canvas->SizeX, Canvas->SizeY);

		const float Shown = FMath::Clamp(Town->GetEndingCardTime() / 0.8f, 0.0f, 1.0f);

		TArray<FString> Lines;
		TArray<FString> Parts;

		Town->GetEndingWords().ParseIntoArray(Parts, TEXT("\n"), false);

		for (const FString& Part : Parts)
		{
			if (Part.IsEmpty())
			{
				Lines.Add(FString());
			}
			else
			{
				Lines.Append(WrapLabel(Part, 24, FMath::Min((Canvas->SizeX / UIScale) * 0.62f, 1100.0f)));
			}
		}

		float Y = (Canvas->SizeY * 0.47f) - (Lines.Num() * 19.0f * UIScale);

		for (const FString& Line : Lines)
		{
			if (!Line.IsEmpty())
			{
				DrawLabelAtScreen(Line, Canvas->SizeX * 0.5f, Y, 24, FLinearColor(0.86f, 0.80f, 0.70f, Shown), true);
			}

			Y += 38.0f * UIScale;
		}

		if (Town->GetEndingCardTime() > 1.5f)
		{
			DrawLabelAtScreen(FString::Printf(TEXT("%d of %d   \u00B7   [E] on"), Town->GetEndingCardNumber(), Town->GetEndingCardCount()), Canvas->SizeX * 0.5f, Canvas->SizeY * 0.9f, 16,
				FLinearColor(0.5f, 0.47f, 0.42f, 0.9f), true);
		}

		return;
	}

	// What nobody is shown: the screen dark, and on it the player's own few words for what went on. Over everything else.
	// (not over the menu the game is stopped with: stopped, the dark does not lift, and the menu has to be seen to be left)
	if (const float Dark = Town->IsStopped() ? 0.0f : Town->GetDark(); Dark > 0.0f)
	{
		DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, Dark), 0.0f, 0.0f, Canvas->SizeX, Canvas->SizeY);

		if (Dark > 0.6f && !Town->GetDarkWords().IsEmpty())
		{
			const float Shown = FMath::Clamp((Dark - 0.6f) / 0.4f, 0.0f, 1.0f);
			const TArray<FString> Lines = WrapLabel(Town->GetDarkWords(), 24, FMath::Min((Canvas->SizeX / UIScale) * 0.62f, 1100.0f));

			float Y = (Canvas->SizeY * 0.47f) - (Lines.Num() * 19.0f * UIScale);

			for (const FString& Line : Lines)
			{
				DrawLabelAtScreen(Line, Canvas->SizeX * 0.5f, Y, 24, FLinearColor(0.86f, 0.80f, 0.70f, Shown), true);
				Y += 38.0f * UIScale;
			}
		}

		if (Dark >= 0.999f)
		{
			return;
		}
	}

	const float LayoutWidth = Canvas->SizeX / UIScale;
	const float LayoutHeight = Canvas->SizeY / UIScale;
	const float CenterX = LayoutWidth * 0.5f;

	if (Town->IsStopped())
	{
		DrawPauseMenu(Town->GetStoppedTitle(), Town->GetStoppedLines(), Town->GetStoppedChoice(),
			Town->GetStoppedPage() > 0 ? TEXT("W / S – Choose     Enter – Select     Esc – Back") : TEXT("W / S – Choose     Enter – Select     Esc – Resume"));
		return;
	}

	if (Town->IsMapUp())
	{
		DrawMap(Town, CenterX);
		return;
	}

	if (Town->IsBagOpen())
	{
		DrawBag(Town, CenterX);
		return;
	}

	// where this is, and what the player has on them
	if (const UTownPlaceData* Place = Town->GetPlace())
	{
		DrawLabel(Place->Name.ToUpper(), 50.0f, 44.0f, 28, GutHUDColors::Text);

		// an older copy of the game, started on a game a later one wrote down: said plainly, since nothing done now is kept
		if (const UGutGameInstance* Run = GetGameInstance<UGutGameInstance>(); Run && Run->bGameIsNewer)
		{
			DrawLabel(FString::Printf(TEXT("This game was kept by build %d. This is an older copy (build %d): nothing done here is saved."), Run->GameBuild, UGutGameInstance::SaveBuild),
				CenterX, 8.0f, 18, GutHUDColors::Warning, true);
		}

		// And the day it is, for whoever keeps a yard and has days to pay for: beside the place's name, where it is always
		// to be seen ("how do I know a day has passed?", 25 November). Lit for a while after it has turned.
		if (const int32 Day = Town->GetDay(); Day > 0)
		{
			DrawLabel(FString::Printf(TEXT("DAY %d"), Day), 62.0f + MeasureLabel(Place->Name.ToUpper(), 28), 52.0f, 18, Town->IsDayNew() ? GutHUDColors::Warning : GutHUDColors::DimText);
		}
	}

	// what the player holds, a line for each of the ways it has come to the cage, the last on the bottom
	if (const TArray<FString> Purses = Town->GetPurses(); !Purses.IsEmpty() && !Town->IsTalking() && !Town->IsShopping())
	{
		float Y = LayoutHeight - 70.0f - ((Purses.Num() - 1) * 28.0f);

		const TArray<ATownGameMode::FTownNeed> Needs = Town->GetNeeds();
		static const TCHAR* Names[] = { TEXT("Water"), TEXT("Food"), TEXT("Body"), TEXT("Mind") };
		TArray<FString> States;
		float StatusWidth = 0.0f;
		for (int32 i = 0; i < FMath::Min<int32>(Needs.Num(), UE_ARRAY_COUNT(Names)); ++i)
		{
			const FString State = FString::Printf(TEXT("%s: %s"), Names[i], *Needs[i].Words);
			StatusWidth += MeasureLabel(State, 17) + (i == 0 ? 0.0f : 26.0f);
			States.Add(State);
		}
		float Width = StatusWidth;
		for (const FString& Purse : Purses)
		{
			Width = FMath::Max(Width, MeasureLabel(Purse, 20));
		}
		const float Top = Y - (States.IsEmpty() ? 8.0f : 38.0f);
		DrawRect(GutHUDColors::Card, 38.0f * UIScale, Top * UIScale, (Width + 24.0f) * UIScale, (LayoutHeight - 32.0f - Top) * UIScale);
		float X = 50.0f;
		for (int32 i = 0; i < States.Num(); ++i)
		{
			const FLinearColor Ink = Needs[i].Level >= 3 ? GutHUDColors::DangerText : (Needs[i].Level == 2 ? GutHUDColors::Warning : GutHUDColors::Text);
			DrawLabel(States[i], X, Y - 30.0f, 17, Ink);
			X += MeasureLabel(States[i], 17) + 26.0f;
		}

		for (const FString& Purse : Purses)
		{
			DrawLabel(Purse, 50.0f, Y, 20, GutHUDColors::Text);

			Y += 28.0f;
		}
	}

	float ControlsRight = 50.0f;
	if (bShowControls && !Town->IsTalking() && !Town->IsShopping())
	{
		// what it does, on the keys, on a pad: three columns, each as wide as its longest line, and the dark behind as wide as all three
		const TCHAR* Controls[][3] =
		{
			{ TEXT("Walk"), TEXT("W A S D"), TEXT("Left stick") },
			{ TEXT("Look"), TEXT("Mouse"), TEXT("Right stick") },
			{ TEXT("Jog"), TEXT("Hold Shift"), TEXT("Hold LB") },
			{ TEXT("Run"), TEXT("Shift twice, hold"), TEXT("Press left stick") },
			{ TEXT("Lock camera"), TEXT("C"), TEXT("D-pad up") },
			{ TEXT("Camera height"), TEXT("V"), TEXT("D-pad down") },
			{ TEXT("Talk, use"), TEXT("E"), TEXT("X") },
			{ TEXT("Back out"), TEXT("Backspace"), TEXT("B") },
			{ TEXT("Stop"), TEXT("Esc"), TEXT("Back") },
		};

		const int32 Size = 17;
		const float Between = 34.0f;
		float Wide[3] = { MeasureLabel(TEXT("KEYS"), Size), MeasureLabel(TEXT("KEYS"), Size), MeasureLabel(TEXT("PAD"), Size) };

		for (const auto& Line : Controls)
		{
			for (int32 Column = 0; Column < 3; ++Column)
			{
				Wide[Column] = FMath::Max(Wide[Column], MeasureLabel(Line[Column], Size));
			}
		}

		const float Left = 50.0f;
		const float Keys = Left + Wide[0] + Between;
		const float Pad = Keys + Wide[1] + Between;
		ControlsRight = Pad + Wide[2] + 12.0f;

		// on something dark, so that it can be read against a lit street
		DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.6f), (Left - 12.0f) * UIScale, 86.0f * UIScale, ((Pad + Wide[2] + 12.0f) - (Left - 12.0f)) * UIScale, (((UE_ARRAY_COUNT(Controls) + 1) * 24.0f) + 16.0f) * UIScale);

		float Y = 92.0f;

		DrawLabel(TEXT("KEYS"), Keys, Y, Size, GutHUDColors::DimText);
		DrawLabel(TEXT("PAD"), Pad, Y, Size, GutHUDColors::DimText);

		Y += 26.0f;

		for (const auto& Line : Controls)
		{
			DrawLabel(Line[0], Left, Y, Size, GutHUDColors::DimText);
			DrawLabel(Line[1], Keys, Y, Size, GutHUDColors::Text);
			DrawLabel(Line[2], Pad, Y, Size, GutHUDColors::Text);

			Y += 24.0f;
		}
	}

	// the bag and the map, each with its key, in the corner where nothing else is: they are what a player looks for and cannot guess
	if (!Town->IsTalking() && !Town->IsShopping())
	{
		const float Right = LayoutWidth - 50.0f;
		const float Top = LayoutHeight - 142.0f;

		DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.5f), (Right - 452.0f) * UIScale, (Top - 10.0f) * UIScale, 488.0f * UIScale, 112.0f * UIScale);

		if (UTexture2D* Satchel = GetBagPicture(FName("bag_satchel")); Satchel && Satchel->GetResource())
		{
			DrawPiece(Satchel, Right - 446.0f, Top - 4.0f, 100.0f, 100.0f, FVector2D(0.0f, 0.0f), FVector2D(1.0f, 1.0f), FLinearColor::White, true);
		}

		DrawLabel(TEXT("YOUR BAG"), Right - 336.0f, Top + 6.0f, 22, GutHUDColors::Warning);
		DrawLabel(TEXT("I  /  D-pad right"), Right - 180.0f, Top + 9.0f, 19, GutHUDColors::Text);

		DrawLabel(TEXT("THE MAP"), Right - 336.0f, Top + 52.0f, 22, GutHUDColors::Warning);
		DrawLabel(TEXT("M  /  Y button"), Right - 180.0f, Top + 55.0f, 19, GutHUDColors::Text);
	}

	const bool bStreetHUD = !Town->IsTalking() && !Town->IsShopping();
	const FString Notice = bStreetHUD ? Town->GetNotice() : FString();
	const FString Prompt = bStreetHUD && Notice.IsEmpty() ? Town->GetPrompt() : FString();
	const TArray<FString> BottomRows = WrapLabel(Notice.IsEmpty() ? Prompt : Notice, 22, Notice.IsEmpty() ? 900.0f : 1040.0f);
	const float BottomHeight = 34.0f + BottomRows.Num() * 32.0f;
	const float BottomTop = LayoutHeight - 168.0f - (BottomRows.IsEmpty() ? 0.0f : BottomHeight);

	// what there is to do here, down the right-hand side, out of the way of the street
	if (const UTownPlaceData* Place = Town->GetPlace(); Place && !Town->IsTalking() && !Town->IsShopping())
	{
		// No wider than leaves the slate over the middle of the street alone, when something is being called out on it. Set
		// from its left edge, as everything else on the screen is, on a dark ground like the keys': it was set from its
		// right edge, each line ending level and beginning wherever it fell, over whatever the sky was doing (25 November).
		const float Column = 430.0f;
		const float Left = LayoutWidth - 50.0f - Column;

		struct FSet
		{
			FString Words;
			int32 Size;
			FLinearColor Ink;
			float Pitch;
			float Before;

			/** 1 a thing still to do, 2 a thing done, 3 a line that carries on under one: each set in from a mark */
			int32 Mark = 0;
		};

		TArray<FSet> Set;

		for (int32 i = 0; i < Place->Errand.Num(); ++i)
		{
			// the first line is the heading
			if (i == 0 && Place->Errand.Num() > 1 && Place->Errand[i].Equals(Place->Name, ESearchCase::IgnoreCase))
			{
				continue;
			}
			const int32 Size = i == 0 ? 20 : 17;
			bool bFirst = true;

			for (const FString& Line : WrapLabel(Place->Errand[i], Size, i == 0 ? Column : Column - 24.0f))
			{
				Set.Add({ Line, Size, i == 0 ? GutHUDColors::Warning : GutHUDColors::Text, i == 0 ? 32.0f : 23.0f, (bFirst && !Set.IsEmpty()) ? 7.0f : 0.0f, i == 0 ? 0 : (bFirst ? 4 : 3) });
				bFirst = false;
			}
		}

		// and, wherever the player is, where what it owns has got to
		if (const FString Owned = Town->GetOwnedLine(); !Owned.IsEmpty())
		{
			bool bFirst = true;

			for (const FString& Line : WrapLabel(Owned, 17, Column))
			{
				Set.Add({ Line, 17, GutHUDColors::Stamina, 23.0f, bFirst ? 10.0f : 0.0f });
				bFirst = false;
			}
		}

		// The work in hand, and how far it has got: its name, and each thing it is made of with a mark that is filled when
		// it is done. ("how do I know which quest I am doing?", "show progress on the quest", 25 November: the work was
		// only in the bag, and said only what it was.) Two pieces of work at most; the rest are in the bag.
		TArray<const FTownMission*> Work;
		Town->GetWorkInHand(Work);

		for (int32 i = 0; i < Work.Num() && i < 2; ++i)
		{
			bool bHeading = true;
			for (const FString& Line : WrapLabel(FString::Printf(TEXT("IN HAND: %s"), *Work[i]->Name.ToUpper()), 17, Column))
			{
				Set.Add({ Line, 17, GutHUDColors::Warning, 25.0f, bHeading ? 14.0f : 0.0f });
				bHeading = false;
			}

			TArray<FString> Things;
			TArray<bool> Done;

			Town->GetMissionTally(*Work[i], Things, Done);

			for (int32 Thing = 0; Thing < Things.Num(); ++Thing)
			{
				bool bFirst = true;

				for (const FString& Line : WrapLabel(Things[Thing], 16, Column - 26.0f))
				{
					Set.Add({ Line, 16, Done[Thing] ? GutHUDColors::DimText : GutHUDColors::Text, 22.0f, 0.0f, bFirst ? (Done[Thing] ? 2 : 1) : 3 });
					bFirst = false;
				}
			}

			// a piece of work with nothing to tick off says what it is, in short
			if (Things.IsEmpty())
			{
				for (const FString& Line : WrapLabel(Town->GetMissionStep(*Work[i]), 16, Column))
				{
					Set.Add({ Line, 16, GutHUDColors::Text, 22.0f, 0.0f });
				}
			}
		}

		if (Work.Num() > 2)
		{
			Set.Add({ FString::Printf(TEXT("and %d more, in your bag"), Work.Num() - 2), 15, GutHUDColors::DimText, 22.0f, 4.0f });
		}

		float High = 0.0f;

		for (const FSet& One : Set)
		{
			High += One.Before + One.Pitch;
		}

		const float MaxHeight = BottomTop - 68.0f;
		if (High > MaxHeight)
		{
			const FSet More{ TEXT("More in your bag"), 16, GutHUDColors::Warning, 24.0f, 6.0f };
			while (!Set.IsEmpty() && High + More.Pitch + More.Before > MaxHeight)
			{
				High -= Set.Last().Before + Set.Last().Pitch;
				Set.Pop();
			}
			Set.Add(More);
			High += More.Pitch + More.Before;
		}

		if (!Set.IsEmpty())
		{
			DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.5f), (Left - 14.0f) * UIScale, 34.0f * UIScale, (Column + 28.0f) * UIScale, (High + 18.0f) * UIScale);
		}

		float Y = 44.0f;

		for (const FSet& One : Set)
		{
			Y += One.Before;

			// the mark: an open square for what is to do, a filled one for what is done
			if (One.Mark == 1 || One.Mark == 2)
			{
				const float Side = 11.0f;
				const float BoxX = Left + 2.0f;
				const float BoxY = Y + 6.0f;

				DrawRect(GutHUDColors::Text, BoxX * UIScale, BoxY * UIScale, Side * UIScale, Side * UIScale);

				if (One.Mark == 1)
				{
					DrawRect(FLinearColor(0.03f, 0.03f, 0.03f, 1.0f), (BoxX + 2.0f) * UIScale, (BoxY + 2.0f) * UIScale, (Side - 4.0f) * UIScale, (Side - 4.0f) * UIScale);
				}
				else
				{
					DrawRect(GutHUDColors::Warning, (BoxX + 2.0f) * UIScale, (BoxY + 2.0f) * UIScale, (Side - 4.0f) * UIScale, (Side - 4.0f) * UIScale);
				}
			}

			if (One.Mark == 4)
			{
				DrawRect(GutHUDColors::DimText, (Left + 5.0f) * UIScale, (Y + 10.0f) * UIScale, 5.0f * UIScale, 5.0f * UIScale);
			}
			DrawLabel(One.Words, Left + (One.Mark > 0 ? 24.0f : 0.0f), Y, One.Size, One.Ink);

			Y += One.Pitch;
		}
	}

	// what is being called out over the place: there is nobody to speak it, so it is written up, as what people say is
	if (const FTownCall* Call = Town->GetCall(); Call && !Town->IsTalking() && !Town->IsShopping())
	{
		const float CallLeft = ControlsRight + 18.0f;
		const float CallRight = LayoutWidth - 510.0f;
		const float CallWidth = FMath::Min(780.0f, CallRight - CallLeft);
		const float CallCenter = FMath::Clamp(CenterX, CallLeft + CallWidth * 0.5f, CallRight - CallWidth * 0.5f);
		const TArray<FString> Said = WrapLabel(Call->Words, 21, CallWidth - 60.0f);
		const float Height = 62.0f + (Said.Num() * 30.0f);

		DrawPanel(CallCenter, 36.0f, CallWidth, Height, EGutPanel::Slate);
		DrawLabel(Call->Speaker.ToUpper(), CallCenter, 46.0f, 16, GutHUDColors::Warning, true);

		float Y = 74.0f;

		for (const FString& Line : Said)
		{
			DrawLabel(Line, CallCenter, Y, 21, GutHUDColors::Text, true);

			Y += 30.0f;
		}

		// what is drawn after this is not on that slate, and is not to be fitted to it
		LastPanel = FBox2D(ForceInit);
	}

	if (Town->IsTalking())
	{
		DrawTalk(Town, CenterX);
		return;
	}

	if (Town->IsShopping())
	{
		if (Town->IsAtBook())
		{
			DrawBook(Town, CenterX);
		}
		else
		{
			DrawShop(Town, CenterX);
		}

		return;
	}

	// what lies about to be picked up catches the light now and then: a small glint, brighter the nearer it is. Without it
	// a tin the size of a hand in a dark street is found only by somebody who was told where it is.
	if (const AGutFighter* Walker = Town->GetWalker())
	{
		const double Time = GetWorld()->GetTimeSeconds();

		int32 Which = 0;

		for (const FVector& Lying : Town->GetFindsLying())
		{
			++Which;

			const float Far = FVector::Dist(Lying, Walker->GetActorLocation());

			if (Far > 900.0f)
			{
				continue;
			}

			const FVector At = Project(Lying, false);

			if (At.Z <= 0.0f || At.X < 0.0f || At.Y < 0.0f || At.X > Canvas->SizeX || At.Y > Canvas->SizeY)
			{
				continue;
			}

			// a flash a quarter of a second long every two seconds or so, each in its own time, over a faint steady point
			const double Beat = FMath::Fmod(Time + (Which * 0.73), 2.1);
			// -GutGlintHeld holds the flash at its brightest, for a picture of it
			static const bool bHeld = FParse::Param(FCommandLine::Get(), TEXT("GutGlintHeld"));

			const float Flash = bHeld ? 1.0f : (Beat < 0.25 ? FMath::Sin(static_cast<float>(Beat / 0.25) * UE_PI) : 0.0f);
			const float Near = 1.0f - FMath::Clamp((Far - 150.0f) / 750.0f, 0.0f, 1.0f);
			const float Bright = FMath::Sqrt(Near) * (0.22f + (0.78f * Flash));
			const float Long = (4.0f + (13.0f * Flash)) * UIScale * (0.6f + (0.4f * Near));
			const float Thin = FMath::Max(1.0f, 1.5f * UIScale);

			// the light a bit of metal throws back: a hot point, short arms as bright as it, and long thin ones fading out
			const FLinearColor Core(1.0f, 0.95f, 0.8f, FMath::Min(Bright * 1.6f, 1.0f));
			const FLinearColor Arm(1.0f, 0.86f, 0.55f, Bright);
			const FLinearColor Far2(1.0f, 0.8f, 0.45f, Bright * 0.45f);

			DrawRect(Far2, At.X - Long, At.Y - (Thin * 0.5f), Long * 2.0f, Thin);
			DrawRect(Far2, At.X - (Thin * 0.5f), At.Y - Long, Thin, Long * 2.0f);
			DrawRect(Arm, At.X - (Long * 0.45f), At.Y - (Thin * 0.5f), Long * 0.9f, Thin);
			DrawRect(Arm, At.X - (Thin * 0.5f), At.Y - (Long * 0.45f), Thin, Long * 0.9f);
			DrawRect(Core, At.X - (Thin * 1.25f), At.Y - (Thin * 1.25f), Thin * 2.5f, Thin * 2.5f);
		}
	}

	if (!BottomRows.IsEmpty())
	{
		const bool bPrompt = !Prompt.IsEmpty();
		const float KeyWidth = bPrompt ? 100.0f : 0.0f;
		float TextWidth = 0.0f;
		for (const FString& Row : BottomRows)
		{
			TextWidth = FMath::Max(TextWidth, MeasureLabel(Row, 22));
		}
		const float Width = FMath::Max(400.0f, TextWidth + KeyWidth + 72.0f);
		DrawPanel(CenterX, BottomTop, Width, BottomHeight, EGutPanel::Steel);
		const float Left = CenterX - Width * 0.5f + 36.0f;
		if (bPrompt)
		{
			DrawLabel(TEXT("E  /  X"), Left, BottomTop + 16.0f, 20, GutHUDColors::Warning);
		}
		for (int32 i = 0; i < BottomRows.Num(); ++i)
		{
			DrawLabel(BottomRows[i], bPrompt ? Left + KeyWidth : CenterX, BottomTop + 15.0f + i * 32.0f, 22, GutHUDColors::Text, !bPrompt);
		}
	}
}

void ATownHUD::DrawTalk(const ATownGameMode* Town, float CenterX)
{
	// heard and not read, if the player has chosen that and the line is spoken: then only what can be said back is written
	const TArray<FString> Said = Town->IsWordsUnwritten() ? TArray<FString>() : WrapLabel(Town->GetWords(), 22, 1080.0f);
	const TArray<FString> Answers = Town->GetAnswers();
	const TArray<bool> Asked = Town->GetAnswersAsked();

	// the day's figures, written whether or not the line is heard
	const TArray<FString> Noted = WrapLabel(Town->GetTalkNote(), 18, 1080.0f);

	TArray<TArray<FString>> Replies;
	int32 ReplyRows = 0;
	for (const FString& Answer : Answers)
	{
		Replies.Add(WrapLabel(Answer, 22, 1000.0f));
		ReplyRows += Replies.Last().Num();
	}
	const float LineHeight = 34.0f;
	const float Height = 96.0f + (Said.Num() * LineHeight) + (Noted.Num() * 28.0f) + (Answers.IsEmpty() ? 40.0f : 26.0f + (ReplyRows * LineHeight)) + 44.0f;
	const float Top = Canvas->SizeY / UIScale - 40.0f - Height;

	// what is said is written on the slate, as the odds are
	DrawPanel(CenterX, Top, 1180.0f, Height, EGutPanel::Slate);

	DrawLabel(Town->GetSpeaker().ToUpper(), CenterX - 540.0f, Top + 22.0f, 30, GutHUDColors::Warning);

	float Y = Top + 78.0f;

	for (const FString& Line : Said)
	{
		DrawLabel(Line, CenterX - 540.0f, Y, 22, GutHUDColors::Text);

		Y += LineHeight;
	}

	for (const FString& Line : Noted)
	{
		DrawLabel(Line, CenterX - 540.0f, Y + 2.0f, 18, GutHUDColors::Stamina);

		Y += 28.0f;
	}

	Y += 26.0f;

	for (int32 i = 0; i < Answers.Num(); ++i)
	{
		const bool bChosen = i == Town->GetTalkChoice();

		// what has been asked already stands back, so that what has not is seen
		const bool bAsked = Asked.IsValidIndex(i) && Asked[i];

		if (bChosen)
		{
			DrawLabel(TEXT(">"), CenterX - 528.0f, Y, 22, GutHUDColors::Warning);
		}
		for (const FString& Row : Replies[i])
		{
			DrawLabel(Row, CenterX - 500.0f, Y, 22, bChosen ? GutHUDColors::Warning : (bAsked ? GutHUDColors::DimText : GutHUDColors::Text));
			Y += LineHeight;
		}
	}

	DrawLabel(Answers.Num() > 1
		? TEXT("W / S or D-pad: choose          E, Enter or A button: say it          Backspace or B button: leave")
		: TEXT("E, Enter or A button: go on"),
		CenterX, Top + Height - 34.0f, 17, GutHUDColors::Text, true);
}

void ATownHUD::DrawShop(const ATownGameMode* Town, float CenterX)
{
	const FString Held = Town->GetShopPurse();
	const float PurseHeight = Held.IsEmpty() ? 0.0f : 30.0f;
	const TArray<FTownShopLine> Lines = Town->GetShopLines();
	const TArray<FString> Said = WrapLabel(Town->GetShopSaid(), 21, 1080.0f);

	// Measure each column before choosing the visible rows. A long description can use
	// another line without moving the prices or making a neighbouring item smaller.
	struct FShopRow
	{
		TArray<FString> Name, Detail, Price, Reason;
		float Height;
	};
	TArray<FShopRow> Rows;
	int32 AboutLines = 0;
	for (const FTownShopLine& Line : Lines)
	{
		FShopRow& Row = Rows.AddDefaulted_GetRef();
		Row.Name = WrapLabel(Line.Name, 21, 314.0f);
		Row.Detail = WrapLabel(Line.Detail, 17, 396.0f);
		Row.Price = WrapLabel(Line.PriceText.IsEmpty() ? FString::Printf(TEXT("%.0f L"), Line.Price) : Line.PriceText, 20, 130.0f);
		Row.Reason = WrapLabel(Line.Why.ToUpper(), 15, 140.0f);
		Row.Height = 12.0f + FMath::Max(FMath::Max(Row.Name.Num() * 30.0f, Row.Detail.Num() * 25.0f),
			FMath::Max(Row.Price.Num() * 29.0f, Row.Reason.Num() * 22.0f));
		AboutLines = FMath::Max(AboutLines, WrapLabel(Line.About, 19, 1040.0f).Num());
	}
	FShopRow& Leave = Rows.AddDefaulted_GetRef();
	Leave.Name.Add(TEXT("Nothing more"));
	Leave.Height = 46.0f;

	const float AboutHeight = AboutLines > 0 ? 12.0f + AboutLines * 28.0f : 0.0f;
	const float FixedHeight = 158.0f + PurseHeight + Said.Num() * 30.0f + AboutHeight;
	const float ListRoom = Canvas->SizeY / UIScale - 100.0f - FixedHeight;
	const int32 Choice = FMath::Clamp(Town->GetShopChoice(), 0, Rows.Num() - 1);
	int32 First = Choice, End = Choice;
	float ListHeight = Rows[Choice].Height;
	while (First > 0 && ListHeight + Rows[First - 1].Height <= ListRoom)
	{
		ListHeight += Rows[--First].Height;
	}
	while (End + 1 < Rows.Num() && ListHeight + Rows[End + 1].Height <= ListRoom)
	{
		ListHeight += Rows[++End].Height;
	}
	const float Height = FixedHeight + ListHeight;
	const float Top = Canvas->SizeY / UIScale - 40.0f - Height;
	const float Left = CenterX - 540.0f;

	// a counter is a slate with prices on it, like the window's
	DrawPanel(CenterX, Top, 1180.0f, Height, EGutPanel::Slate);

	DrawLabel(Town->GetShopTitle(), Left, Top + 16.0f, 30, GutHUDColors::Warning);
	if (!Held.IsEmpty())
	{
		DrawLabel(Held, Left, Top + 61.0f, 19, GutHUDColors::Text);
	}
	float Y = Top + 78.0f + PurseHeight;

	// what was said in refusing is lit for a moment, so that asking is seen to have been answered
	const FLinearColor SaidInk = Town->GetShopRefusedAgo() < 1.4f ? GutHUDColors::Warning : GutHUDColors::Text;

	for (const FString& Line : Said)
	{
		DrawLabel(Line, Left, Y, 21, SaidInk);

		Y += 30.0f;
	}

	Y += 16.0f;

	for (int32 i = First; i <= End; ++i)
	{
		const FTownShopLine* Item = Lines.IsValidIndex(i) ? &Lines[i] : nullptr;
		const FLinearColor Ink = i == Choice ? GutHUDColors::Warning : (Item && !Item->bCanBuy ? GutHUDColors::DimText : GutHUDColors::Text);
		if (i == Choice)
		{
			DrawLabel(TEXT(">"), Left, Y, 21, Ink);
		}
		const FShopRow& Row = Rows[i];
		const auto Column = [this, Y](const TArray<FString>& Words, float X, int32 Size, float Pitch, const FLinearColor& Color, bool bRight = false)
		{
			for (int32 r = 0; r < Words.Num(); ++r)
			{
				DrawLabel(Words[r], bRight ? X - MeasureLabel(Words[r], Size) : X, Y + r * Pitch, Size, Color);
			}
		};
		Column(Row.Name, Left + 28.0f, 21, 30.0f, Ink);
		Column(Row.Detail, Left + 366.0f, 17, 25.0f, GutHUDColors::DimText);
		Column(Row.Price, Left + 914.0f, 20, 29.0f, Ink, true);
		Column(Row.Reason, Left + 940.0f, 15, 22.0f, Item && Item->bWorn ? GutHUDColors::Stamina : GutHUDColors::DimText);
		Y += Row.Height;
	}

	if (Lines.IsValidIndex(Town->GetShopChoice()))
	{
		const FTownShopLine& Selected = Lines[Town->GetShopChoice()];
		float AboutY = Top + Height - 58.0f - AboutHeight + 16.0f;

		for (const FString& About : WrapLabel(Selected.About, 19, 1040.0f))
		{
			DrawLabel(About, Left + 20.0f, AboutY, 19, GutHUDColors::DimText);

			AboutY += 28.0f;
		}
	}

	DrawLabel(FString::Printf(TEXT("W / S or D-pad: choose          E, Enter or A button: %s          Backspace or B button: leave"), *Town->GetShopVerb()), CenterX, Top + Height - 34.0f, 17, GutHUDColors::Text, true);
}

void ATownHUD::DrawBook(const ATownGameMode* Town, float CenterX)
{
	const FString Held = Town->GetShopPurse();
	const float PurseHeight = Held.IsEmpty() ? 0.0f : 30.0f;
	const TArray<FTownShopLine> Lines = Town->GetShopLines();
	const TArray<FString> Said = WrapLabel(Town->GetShopSaid(), 21, 1080.0f);
	const int32 Choice = Town->GetShopChoice();

	// three things side by side: the picture of whoever the choice is on, the list, and what there is to know of them
	const float PictureWide = 300.0f;
	const float PictureHigh = 400.0f;
	const float LineHeight = 38.0f;

	const float Left = CenterX - 540.0f;
	const float ListLeft = Left + PictureWide + 26.0f;
	const float ListWide = 370.0f;
	const float AboutLeft = ListLeft + ListWide + 34.0f;
	const float AboutWidth = Left + 1080.0f - AboutLeft;
	FGutStableFighter Person;
	int32 Lot = 0;
	const bool bSomebody = Town->GetBookPerson(Choice, Person, Lot);
	const FTownShopLine* Selected = Lines.IsValidIndex(Choice) ? &Lines[Choice] : nullptr;

	TArray<FString> Age, Billing, Reason;
	if (bSomebody)
	{
		Age = WrapLabel(FString::Printf(TEXT("About %d years old  ·  %s"), ATownGameMode::GetAgeOf(Person),
			Lot > 0 ? *FString::Printf(TEXT("lot %d, for sale"), Lot) : TEXT("tagged, signs for a wage")), 18, AboutWidth);
		Billing = WrapLabel(Person.Billing.ToString() + (Person.bOwned ? TEXT("") : TEXT(" Not for sale: signs with you for a wage and a share of each purse.")), 17, AboutWidth);
		if (Selected)
		{
			Reason = WrapLabel(Selected->Why.ToUpper(), 16, AboutWidth);
		}
	}
	const float DetailsHeight = 250.0f + Age.Num() * 26.0f + Billing.Num() * 25.0f + Reason.Num() * 24.0f;
	const float FixedHeight = 174.0f + PurseHeight + Said.Num() * 30.0f;
	const float ViewHeight = Canvas->SizeY / UIScale;
	const int32 Visible = FMath::Clamp(FMath::FloorToInt((ViewHeight - 100.0f - FixedHeight) / LineHeight), 1, Lines.Num() + 1);
	const int32 First = FMath::Max(0, Choice + 1 - Visible);
	const float Middle = FMath::Max3(PictureHigh, Visible * LineHeight, DetailsHeight);
	const float Height = FixedHeight + Middle;
	const float Top = ViewHeight - 40.0f - Height;

	DrawPanel(CenterX, Top, 1180.0f, Height, EGutPanel::Slate);

	DrawLabel(Town->GetShopTitle(), Left, Top + 16.0f, 30, GutHUDColors::Warning);
	if (!Held.IsEmpty())
	{
		DrawLabel(Held, Left, Top + 61.0f, 19, GutHUDColors::Text);
	}
	float Y = Top + 78.0f + PurseHeight;

	for (const FString& Line : Said)
	{
		DrawLabel(Line, Left, Y, 21, GutHUDColors::Text);

		Y += 30.0f;
	}

	Y += 14.0f;

	// the picture, in a frame, or the frame alone when the choice is on nobody
	DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f), (Left - 4.0f) * UIScale, (Y - 4.0f) * UIScale, (PictureWide + 8.0f) * UIScale, (PictureHigh + 8.0f) * UIScale);

	if (UTextureRenderTarget2D* Picture = Town->GetBookPicture(); Picture && Picture->GetResource() && Canvas && bSomebody)
	{
		FCanvasTileItem Tile(FVector2D(Left * UIScale, Y * UIScale), Picture->GetResource(), FVector2D(PictureWide * UIScale, PictureHigh * UIScale), FVector2D(0.0f, 0.0f), FVector2D(1.0f, 1.0f), FLinearColor::White);

		Tile.BlendMode = SE_BLEND_Opaque;

		Canvas->DrawItem(Tile);
	}

	float LineY = Y;

	for (int32 i = First; i < First + Visible; ++i)
	{
		const bool bChosen = i == Choice;
		if (bChosen)
		{
			DrawLabel(TEXT(">"), ListLeft, LineY, 20, GutHUDColors::Warning);
		}

		if (i == Lines.Num())
		{
			DrawLabel((Town->IsBidding() ? (Town->IsSaleLive() ? TEXT("Leave the table") : TEXT("Let it go")) : TEXT("Nothing more")), ListLeft + 26.0f, LineY, 21, bChosen ? GutHUDColors::Warning : GutHUDColors::Text);
			break;
		}

		const FTownShopLine& Line = Lines[i];
		const FLinearColor Ink = bChosen ? GutHUDColors::Warning : (Line.bCanBuy ? GutHUDColors::Text : GutHUDColors::DimText);
		const FString Price = Line.PriceText.IsEmpty() ? FString::Printf(TEXT("%.0f L"), Line.Price) : Line.PriceText;

		// the price as large as the name leaves room for: a wage ("6 L a day") ran into the name before it (24 November)
		const float NameWide = 26.0f + MeasureLabel(Line.Name, 20);

		int32 PriceSize = 20;

		while (PriceSize > 13 && NameWide + 14.0f + MeasureLabel(Price, PriceSize) > ListWide)
		{
			--PriceSize;
		}

		DrawLabel(Line.Name, ListLeft + 26.0f, LineY, 20, Ink, false, ListWide - MeasureLabel(Price, PriceSize) - 40.0f);
		DrawLabel(Price, ListLeft + ListWide - MeasureLabel(Price, PriceSize), LineY + ((20 - PriceSize) * 0.6f), PriceSize, Ink);

		LineY += LineHeight;
	}

	// what there is to know of the one the choice is on
	if (bSomebody && (Lines.IsValidIndex(Choice) || Town->IsBidding()))
	{
		float AboutY = Y;

		DrawLabel(Person.FighterName.ToString().ToUpper(), AboutLeft, AboutY, 26, GutHUDColors::Warning);

		AboutY += 40.0f;

		for (const FString& Row : Age)
		{
			DrawLabel(Row, AboutLeft, AboutY, 18, GutHUDColors::Text);
			AboutY += 26.0f;
		}
		AboutY += 10.0f;

		// each of the four things a fighter is taught, as marks out of five
		const TPair<const TCHAR*, int32> Taught[] = { { TEXT("Strength"), Person.Strength }, { TEXT("Speed"), Person.Speed }, { TEXT("Nerve"), Person.Nerve }, { TEXT("Cunning"), Person.Cunning } };

		for (const TPair<const TCHAR*, int32>& One : Taught)
		{
			DrawLabel(One.Key, AboutLeft, AboutY, 17, GutHUDColors::DimText);

			for (int32 Mark = 0; Mark < 5; ++Mark)
			{
				DrawRect(Mark < One.Value ? GutHUDColors::Warning : FLinearColor(1.0f, 1.0f, 1.0f, 0.12f),
					(AboutLeft + 124.0f + (Mark * 26.0f)) * UIScale, (AboutY + 5.0f) * UIScale, 20.0f * UIScale, 12.0f * UIScale);
			}

			DrawLabel(FString::FromInt(One.Value), AboutLeft + 124.0f + (5 * 26.0f) + 8.0f, AboutY, 17, GutHUDColors::Text);

			AboutY += 28.0f;
		}

		AboutY += 10.0f;

		DrawLabel(Person.Weapon ? FString::Printf(TEXT("Fights with the %s"), *Person.Weapon->DisplayName.ToString().ToLower()) : FString(TEXT("Fights with bare hands")), AboutLeft, AboutY, 18, GutHUDColors::Text);

		AboutY += 28.0f;

		DrawLabel(Person.Wins > 0 ? FString::Printf(TEXT("In the cage: %d %s, and alive"), Person.Wins, Person.Wins == 1 ? TEXT("fight won") : TEXT("fights won")) : FString(TEXT("In the cage: never yet")),
			AboutLeft, AboutY, 18, Person.Wins > 0 ? GutHUDColors::Text : GutHUDColors::DimText);

		AboutY += 36.0f;

		// how they came to be here, and why they cannot be had, if they cannot
		for (const FString& Told : Billing)
		{
			DrawLabel(Told, AboutLeft, AboutY, 17, GutHUDColors::DimText);
			AboutY += 25.0f;
		}
		for (const FString& Why : Reason)
		{
			DrawLabel(Why, AboutLeft, AboutY + 6.0f, 16, Selected && Selected->bWorn ? GutHUDColors::Stamina : GutHUDColors::DangerText);
			AboutY += 24.0f;
		}
	}

	DrawLabel(FString::Printf(TEXT("W / S or D-pad: choose          E, Enter or A button: %s          Backspace or B button: %s"), *Town->GetShopVerb(), Town->IsBidding() ? (Town->IsSaleLive() ? TEXT("leave the table") : TEXT("let it go")) : TEXT("leave")),
		CenterX, Top + Height - 34.0f, 17, GutHUDColors::Text, true);
}

UTexture2D* ATownHUD::GetBagPicture(const FName& Name)
{
	if (Name.IsNone())
	{
		return nullptr;
	}

	if (const TObjectPtr<UTexture2D>* Fetched = BagPictures.Find(Name))
	{
		return *Fetched;
	}

	// looked for once, found or not
	UTexture2D* Picture = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Gut/Art/UI/%s.%s"), *Name.ToString(), *Name.ToString()), nullptr, LOAD_NoWarn | LOAD_Quiet);

#if WITH_EDITOR
	// shown whole the first time it is looked at: a picture not yet made ready is drawn as the engine's grey squares, which
	// is what the note was for its first moments (25 November)
	if (Picture)
	{
		FTextureCompilingManager::Get().FinishCompilation({ Picture });
	}
#endif

	BagPictures.Add(Name, Picture);

	return Picture;
}

/** Where on Mother Ledger's leaf (bag_note_book) its ruled lines and columns are, as parts of the picture's width and height */
namespace TownSheet
{
	/**
	 *  The ruled line under its head ("OWED TO M. LEDGER."), and how far each line is under the last: measured from the
	 *  picture, which has twelve lines from 0.106 to 0.834 of its height. The heads of the two columns of figures sit on
	 *  the first, and a row on each of the eleven under it.
	 */
	inline constexpr float First = 0.106f;
	inline constexpr float Pitch = 0.0662f;

	/**
	 *  Where the day and the words begin, and where the two columns of figures end: what it did to the debt, up to the
	 *  first of the paper's two red rules (0.808 of its width), and what was owed after, beyond the second (0.849)
	 */
	inline constexpr float Day = 0.045f;
	inline constexpr float What = 0.15f;
	inline constexpr float Sum = 0.795f;
	inline constexpr float Owed = 0.965f;
}

void ATownHUD::DrawBag(const ATownGameMode* Town, float CenterX)
{
	const TArray<FTownBagLine> Things = Town->GetBagLines();
	const int32 Choice = Town->GetBagChoice();

	// the street stands back behind it
	DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.72f), 0.0f, 0.0f, Canvas->SizeX, Canvas->SizeY);

	const float Wide = 1640.0f;
	const float High = 980.0f;
	const float Top = (Canvas->SizeY / UIScale - High) * 0.5f;
	const float Left = CenterX - (Wide * 0.5f);

	DrawPanel(CenterX, Top, Wide, High, EGutPanel::Slate);

	// the bag itself, and what is in the fighter already for the fight ahead
	UTexture2D* Satchel = GetBagPicture(FName("bag_satchel"));

	if (Satchel && Satchel->GetResource())
	{
		DrawPiece(Satchel, Left + 30.0f, Top + 12.0f, 100.0f, 100.0f, FVector2D(0.0f, 0.0f), FVector2D(1.0f, 1.0f), FLinearColor::White, true);
	}

	DrawLabel(TEXT("YOUR BAG"), Left + 144.0f, Top + 30.0f, 34, GutHUDColors::Warning);

	if (const FString Ahead = Town->GetShopPurse(); !Ahead.IsEmpty())
	{
		DrawLabel(Ahead, Left + 146.0f, Top + 80.0f, 16, GutHUDColors::Stamina);
	}

	// everything in it, down the left, a part at a time
	const float ListLeft = Left + 44.0f;
	const float CountRight = Left + 560.0f;
	const float LineHeight = 33.0f;

	const float ListTop = Top + 132.0f;
	const float ListEnd = Top + High - 88.0f;
	int32 First = FMath::Clamp(Choice, 0, Things.Num());
	float Used = First == Things.Num() ? LineHeight + 16.0f : LineHeight + 26.0f;
	while (First > 0)
	{
		const bool bSection = First == Things.Num() || Things[First].Part != Things[First - 1].Part;
		const float Extra = LineHeight + (bSection ? 38.0f : 0.0f);
		if (Used + Extra > ListEnd - ListTop)
		{
			break;
		}
		Used += Extra;
		--First;
	}
	float Y = ListTop;
	FString Part;

	for (int32 i = First; i <= Things.Num(); ++i)
	{
		const bool bChosen = i == Choice;


		// under the things, the line that shuts it
		if (i == Things.Num())
		{
			if (Y + 16.0f + LineHeight > ListEnd)
			{
				break;
			}
			if (bChosen)
			{
				DrawLabel(TEXT(">"), ListLeft, Y + 16.0f, 21, GutHUDColors::Warning);
			}
			DrawLabel(TEXT("Shut the bag"), ListLeft + 28.0f, Y + 16.0f, 21, bChosen ? GutHUDColors::Warning : GutHUDColors::Text);
			break;
		}

		const FTownBagLine& Thing = Things[i];

		if (Y + LineHeight + (Thing.Part != Part ? (i == First ? 26.0f : 38.0f) : 0.0f) > ListEnd)
		{
			break;
		}
		if (Thing.Part != Part)
		{
			Part = Thing.Part;

			Y += i == First ? 0.0f : 12.0f;

			DrawLabel(Part, ListLeft, Y, 15, GutHUDColors::DimText);
			DrawRect(FLinearColor(1.0f, 1.0f, 1.0f, 0.12f), (ListLeft + MeasureLabel(Part, 15) + 14.0f) * UIScale, (Y + 10.0f) * UIScale, (Left + 730.0f - ListLeft - MeasureLabel(Part, 15) - 14.0f) * UIScale, FMath::Max(1.0f, 2.0f * UIScale));

			Y += 26.0f;
		}

		const FLinearColor Ink = bChosen ? GutHUDColors::Warning : GutHUDColors::Text;

		if (bChosen)
		{
			DrawLabel(TEXT(">"), ListLeft, Y, 21, Ink);
		}
		const float CountWidth = MeasureLabel(Thing.Count, 19);
		DrawLabel(Thing.Name, ListLeft + 28.0f, Y, 21, Ink, false, CountRight - CountWidth - ListLeft - 48.0f);

		if (!Thing.Count.IsEmpty())
		{
			DrawLabel(Thing.Count, CountRight - MeasureLabel(Thing.Count, 19), Y + 2.0f, 19, Ink);
		}

		// how it stands: with the player, worn, or why it cannot be used now
		if (!Thing.Why.IsEmpty())
		{
			DrawLabel(Thing.Why.ToUpper(), CountRight + 16.0f, Y + 6.0f, 14, Thing.Kind == ETownBagKind::Good ? GutHUDColors::DimText : GutHUDColors::Stamina, false, 158.0f);
		}

		Y += LineHeight;
	}

	// and the thing the player is on, on the right: its picture, and what there is to know about it
	const float PageLeft = Left + 800.0f;
	const float PageWide = 790.0f;

	DrawRect(FLinearColor(1.0f, 1.0f, 1.0f, 0.12f), (Left + 765.0f) * UIScale, (Top + 126.0f) * UIScale, FMath::Max(1.0f, 2.0f * UIScale), (High - 216.0f) * UIScale);

	const bool bOnThing = Things.IsValidIndex(Choice);

	UTexture2D* Picture = bOnThing ? GetBagPicture(Things[Choice].Picture) : Satchel;

	// a paper with a book written on it has most of the page, so that its rows can be read; its name goes over it
	const bool bSheet = bOnThing && !Things[Choice].Sheet.IsEmpty();

	const bool bAsking = Town->IsBagAsking();
	const TArray<FString> Said = WrapLabel(Town->GetBagSaid(), 19, bAsking ? 580.0f : PageWide);
	TArray<FString> Detail;
	TArray<TArray<FString>> Paragraphs;
	float TextHeight = bSheet ? 34.0f : 70.0f;
	if (bOnThing && !bSheet)
	{
		Detail = WrapLabel(Things[Choice].Detail, 18, PageWide);
		TextHeight += Detail.Num() * 26.0f + 10.0f;
	}
	if (bOnThing && !bAsking)
	{
		for (const FString& About : Things[Choice].About)
		{
			const TArray<FString>& Rows = Paragraphs.Add_GetRef(WrapLabel(About, 18, PageWide));
			TextHeight += Rows.Num() * 26.0f + 10.0f;
		}
		TextHeight += Said.Num() * 27.0f + 8.0f;
	}

	const float BoxTop = Top + (bSheet ? 124.0f : 116.0f);
	const float BoxHigh = Picture ? FMath::Clamp(Top + High - 66.0f - BoxTop - TextHeight, 0.0f, bSheet ? 552.0f : 430.0f) : 0.0f;

	if (Picture && Picture->GetResource() && BoxHigh > 0.0f)
	{
		// whole, in its own shape, as large as its place allows
		const float Fit = FMath::Min(PageWide / FMath::Max(1, Picture->GetSizeX()), BoxHigh / FMath::Max(1, Picture->GetSizeY()));
		const float PictureWide = Picture->GetSizeX() * Fit;
		const float PictureHigh = Picture->GetSizeY() * Fit;

		const float PictureLeft = PageLeft + ((PageWide - PictureWide) * 0.5f);
		const float PictureTop = BoxTop + ((BoxHigh - PictureHigh) * 0.5f);

		DrawPiece(Picture, PictureLeft, PictureTop, PictureWide, PictureHigh, FVector2D(0.0f, 0.0f), FVector2D(1.0f, 1.0f), FLinearColor::White, true);

		// a paper with a book kept on it: its rows written on it by hand, a page of them at a time, oldest first, so that the
		// last line of the last page is what is owed now. Where on the paper its lines are is measured from the picture
		// (bag_note_book: a leaf of a ledger, ruled, with its head and her mark already on it).
		if (bOnThing && !Things[Choice].Sheet.IsEmpty())
		{
			const TArray<FTownSheetRow>& Rows = Things[Choice].Sheet;

			const int32 Pages = ATownGameMode::GetSheetPages(Rows.Num());
			const int32 Page = Town->GetSheetPage(Rows.Num());

			const float Pitch = PictureHigh * TownSheet::Pitch;
			const float Size = Pitch * 0.56f;
			const FLinearColor Ink(0.035f, 0.03f, 0.05f, 0.92f);
			const FLinearColor Faint(0.035f, 0.03f, 0.05f, 0.6f);

			const float DayX = PictureLeft + (PictureWide * TownSheet::Day);
			const float WhatX = PictureLeft + (PictureWide * TownSheet::What);
			const float SumX = PictureLeft + (PictureWide * TownSheet::Sum);
			const float OwedX = PictureLeft + (PictureWide * TownSheet::Owed);

			// each row sits on a ruled line: its words end a little above it
			float RowY = PictureTop + (PictureHigh * TownSheet::First) - (Size * 1.5f);

			DrawHand(TEXT("written"), SumX, RowY, Size * 0.8f, Faint, true);
			DrawHand(TEXT("owed"), OwedX, RowY, Size * 0.8f, Faint, true);

			for (int32 i = Page * ATownGameMode::SheetRows; i < FMath::Min(Rows.Num(), (Page + 1) * ATownGameMode::SheetRows); ++i)
			{
				RowY += Pitch;

				DrawHand(Rows[i].Day, DayX, RowY, Size, Faint, false, WhatX - DayX - 4.0f);
				DrawHand(Rows[i].What, WhatX, RowY, Size, Ink, false, SumX - WhatX - (PictureWide * 0.09f));
				DrawHand(Rows[i].Sum, SumX, RowY, Size, Ink, true);
				DrawHand(Rows[i].Owed, OwedX, RowY, Size, i == Rows.Num() - 1 ? FLinearColor(0.45f, 0.03f, 0.03f, 0.95f) : Ink, true);
			}

			if (Pages > 1)
			{
				DrawLabel(FString::Printf(TEXT("page %d of %d  ·  A / D or D-pad left / right: turn the page"), Page + 1, Pages), PageLeft + (PageWide * 0.5f), BoxTop + BoxHigh + 6.0f, 16, GutHUDColors::Warning, true);
			}
		}
	}

	float PageY = BoxTop + BoxHigh + (bSheet ? 34.0f : 22.0f);

	if (bOnThing)
	{
		const FTownBagLine& Thing = Things[Choice];

		// (over the paper, where it is a sheet)
		const float NameY = bSheet ? Top + 70.0f : PageY;

		DrawLabel(Thing.Name.ToUpper(), PageLeft, NameY, 28, GutHUDColors::Warning, false, PageWide - MeasureLabel(Thing.Count, 24) - 24.0f);

		if (!Thing.Count.IsEmpty())
		{
			DrawLabel(Thing.Count, PageLeft + PageWide - MeasureLabel(Thing.Count, 24), NameY + 4.0f, 24, GutHUDColors::Text);
		}

		PageY += bSheet ? 0.0f : 48.0f;

		// (a sheet says its own terms in what is written under it, and has no room for them twice)
		if (!bSheet)
		{
			for (const FString& Row : Detail)
			{
				DrawLabel(Row, PageLeft, PageY, 18, GutHUDColors::DimText);
				PageY += 26.0f;
			}
			PageY += 10.0f;
		}
		for (const TArray<FString>& Paragraph : Paragraphs)
		{
			for (const FString& Row : Paragraph)
			{
				DrawLabel(Row, PageLeft, PageY, 18, GutHUDColors::Text);
				PageY += 26.0f;
			}
			PageY += 10.0f;
		}
	}
	else
	{
		DrawLabel(TEXT("Everything you have on you is in here."), PageLeft, PageY, 20, GutHUDColors::DimText);

		PageY += 34.0f;
	}

	// what came of the last thing done: while who it is for is being asked, that is said where it is asked

	for (const FString& Line : Town->IsBagAsking() ? TArray<FString>() : Said)
	{
		DrawLabel(Line, PageLeft, PageY + 8.0f, 19, GutHUDColors::Warning);

		PageY += 27.0f;
	}

	const FString Verb = Town->GetShopVerb();

	// who a thing is for, asked over the page
	if (Town->IsBagAsking())
	{
		const TArray<FTownBagTaker> Takers = Town->GetBagTakers(Town->GetBagAsked());

		const float AskWide = 660.0f;
		const float AskBase = 126.0f + (Said.IsEmpty() ? 0.0f : 12.0f + Said.Num() * 27.0f);
		const int32 Visible = FMath::Clamp(FMath::FloorToInt((High - 160.0f - AskBase) / 38.0f), 1, Takers.Num() + 1);
		const int32 FirstTaker = FMath::Max(0, Town->GetBagAskChoice() + 1 - Visible);
		const float AskHigh = AskBase + Visible * 38.0f;
		const float AskTop = FMath::Min(PageY + 6.0f, Top + High - 74.0f - AskHigh);
		const float AskCenter = PageLeft + (PageWide * 0.5f);
		const float AskLeft = AskCenter - (AskWide * 0.5f) + 36.0f;

		DrawPanel(AskCenter, AskTop, AskWide, AskHigh, EGutPanel::Steel);
		DrawLabel(TEXT("WHO IS IT FOR?"), AskLeft, AskTop + 24.0f, 26, GutHUDColors::Warning);

		float AskY = AskTop + 80.0f;

		for (int32 i = FirstTaker; i < FirstTaker + Visible; ++i)
		{
			const bool bChosen = i == Town->GetBagAskChoice();
			const TCHAR* Mark = bChosen ? TEXT(">  ") : TEXT("    ");

			if (i == Takers.Num())
			{
				DrawLabel(FString(Mark) + TEXT("Nobody: it keeps"), AskLeft, AskY, 21, bChosen ? GutHUDColors::Warning : GutHUDColors::Text);

				break;
			}

			DrawLabel(FString(Mark) + Takers[i].Name, AskLeft, AskY, 21, bChosen ? GutHUDColors::Warning : (Takers[i].bCan ? GutHUDColors::Text : GutHUDColors::DimText), false, 330.0f);

			if (!Takers[i].Why.IsEmpty())
			{
				DrawLabel(Takers[i].Why.ToUpper(), AskLeft + 380.0f, AskY + 6.0f, 14, GutHUDColors::DimText);
			}

			AskY += 38.0f;
		}

		AskY = AskTop + 92.0f + Visible * 38.0f;
		for (const FString& Row : Said)
		{
			DrawLabel(Row, AskLeft, AskY, 19, GutHUDColors::Warning);
			AskY += 27.0f;
		}

		// what is drawn after this is on the bag's own slate again
		LastPanel = FBox2D(ForceInit);

		DrawLabel(TEXT("W / S or D-pad: choose          E, Enter or A button: give it          Backspace or B button: back to the bag"), CenterX, Top + High - 38.0f, 17, GutHUDColors::Text, true);
		return;
	}

	DrawLabel(Verb.IsEmpty()
		? FString(TEXT("W / S or D-pad: choose          I, Backspace or B button: shut the bag"))
		: FString::Printf(TEXT("W / S or D-pad: choose          E, Enter or A button: %s          I, Backspace or B button: shut the bag"), *Verb),
		CenterX, Top + High - 38.0f, 17, GutHUDColors::Text, true);
}

void ATownHUD::DrawMap(const ATownGameMode* Town, float CenterX)
{
	if (!MapPicture)
	{
		MapPicture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Gut/Art/UI/ui_map.ui_map"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	// the street stands back behind it
	DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.72f), 0.0f, 0.0f, Canvas->SizeX, Canvas->SizeY);

	if (!MapPicture || !MapPicture->GetResource())
	{
		DrawLabel(TEXT("There is no map of the town here."), CenterX, 500.0f, 26, GutHUDColors::Text, true);
		return;
	}

	// the whole picture, as tall as the screen allows, in its own shape
	const float ViewHeight = Canvas->SizeY / UIScale;
	const TArray<FString> Owned = WrapLabel(Town->GetOwnedLine(), 19, FMath::Min(CenterX * 2.0f - 100.0f, 1140.0f));
	const float Available = ViewHeight - 148.0f - Owned.Num() * 28.0f;
	const float Aspect = static_cast<float>(MapPicture->GetSizeX()) / FMath::Max(1, MapPicture->GetSizeY());
	const float High = FMath::Min(Available, (CenterX * 2.0f - 64.0f) / Aspect);
	const float Wide = High * Aspect;
	const float Left = CenterX - (Wide * 0.5f);
	const float Top = 70.0f + (Available - High) * 0.5f;

	DrawPiece(MapPicture, Left, Top, Wide, High, FVector2D(0.0f, 0.0f), FVector2D(1.0f, 1.0f), FLinearColor::White);

	LoadLook();

	// where the player is: the figure the cage's screens are drawn with, breathing a little so that the eye finds it
	FVector2D Spot;

	if (Town->GetMapSpot(Spot))
	{
		const float X = Left + (Spot.X * Wide);
		const float Y = Top + (Spot.Y * High);
		const float Beat = 1.0f + (0.12f * FMath::Sin(GetWorld()->GetRealTimeSeconds() * 5.0f));

		if (FigureStencil && FigureStencil->GetResource())
		{
			const FVector2D From(0.14f, 0.03f);
			const FVector2D To(0.86f, 0.97f);

			const float FigureHigh = 46.0f * Beat;
			const float FigureWide = FigureHigh * ((To.X - From.X) * FigureStencil->GetSizeX()) / FMath::Max((To.Y - From.Y) * FigureStencil->GetSizeY(), 1.0f);

			// its feet on the spot
			DrawPiece(FigureStencil, X - (FigureWide * 0.5f), Y - FigureHigh, FigureWide, FigureHigh, From, To, GutHUDColors::Warning);
		}

		DrawLabel(TEXT("YOU"), X, Y + 4.0f, 18, GutHUDColors::Warning, true);
	}

	if (const UTownPlaceData* Place = Town->GetPlace())
	{
		DrawLabel(FString::Printf(TEXT("YOU ARE IN %s"), *Place->Name.ToUpper()), CenterX, 22.0f, 26, GutHUDColors::Text, true);
	}

	float FooterY = ViewHeight - 62.0f - Owned.Num() * 28.0f;
	for (const FString& Row : Owned)
	{
		DrawLabel(Row, CenterX, FooterY, 19, GutHUDColors::Text, true);
		FooterY += 28.0f;
	}

	DrawLabel(TEXT("M, Backspace, or the Y or B button: put the map away"), CenterX, ViewHeight - 54.0f, 17, GutHUDColors::Text, true);
}

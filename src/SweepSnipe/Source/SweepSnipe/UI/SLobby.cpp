// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SLobby.h"
#include "Algo/AnyOf.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/SweepSnipeGameState.h"
#include "Game/SweepSnipeTravelSubsystem.h"
#include "HAL/PlatformTime.h"
#include "Player/SweepSnipePlayerController.h"
#include "Settings/SweepSnipeSettings.h"
#include "UI/HudStyle.h"
#include "UI/MenuStyle.h"
#include "UI/PlayerRank.h"
#include "UI/SRatingChange.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SweepSnipeMenu"

using namespace SweepSnipe;

namespace
{
	// Behind the players' rows.
	const FLinearColor Plate(0.05f, 0.075f, 0.1f, 0.85f);
	const FLinearColor MyPlate(0.03f, 0.13f, 0.22f, 0.9f);
	const FLinearColor OpenPlate(0.02f, 0.03f, 0.04f, 0.6f);
	const FLinearColor RatingPlate(0.008f, 0.012f, 0.018f, 0.92f);
	/** The menu's dim colour is hard to read on them. */
	const FLinearColor PlateLabel(0.65f, 0.72f, 0.78f, 1.f);
}

void SLobby::Construct(const FArguments& InArgs)
{
	PlayerController = InArgs._PlayerController;
	const TSharedRef<SWidget> Menu = MakeRows();
	const TSharedRef<SWidget> Settings = MakeSettings();
	MenuStyle::LinkColumn(Menu, EUINavigation::Right, [this]() { return IsHost() ? MapSetting.Pin() : nullptr; });
	MenuStyle::LinkColumn(Settings, EUINavigation::Left, [this]() { return GetFirstFocus(); });
	SAssignNew(RatingChange, SRatingChange)
		.Rating_Lambda([this]() { return GetMine() ? GetMine()->GetRating().Get(0) : 0; })
		.Change_Lambda([this]() { return GetMine() ? GetMine()->GetRatingChange() : 0; });
	// Whichever controller the player has by then.
	auto Tell = [this](void (ASweepSnipePlayerController::*What)())
	{
		return FSimpleDelegate::CreateSPLambda(this, [this, What]()
		{
			if (PlayerController.IsValid())
			{
				(PlayerController.Get()->*What)();
			}
		});
	};
	Build(InArgs._Travel, Tell(&ASweepSnipePlayerController::Leave), Tell(&ASweepSnipePlayerController::Quit),
		SNew(SOverlay)
		+ SOverlay::Slot()[ SNew(SImage).Image(MenuStyle::White()).ColorAndOpacity_Lambda([this]() { return GetCover(); }) ]
		+ SOverlay::Slot()[ MenuStyle::SideFade() ]
		+ SOverlay::Slot().VAlign(VAlign_Center).Padding(80.f, 0.f)
		[
			// One row, so the players stay level with the title as the menu under it changes height.
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(460.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(LOCTEXT("LobbyTitle", "DUEL LOBBY")).Font(MenuStyle::Font(52)).ColorAndOpacity(MenuStyle::Text)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 26.f)
					[
						SNew(STextBlock).Text_Lambda([this]() { return GetTitle(GetMatchText()); }).Font(MenuStyle::Font(16, false)).ColorAndOpacity(MenuStyle::Accent)
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						Menu
					]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(40.f, 16.f, 0.f, 0.f) // The title has room above its letters.
			[
				SNew(SBox).WidthOverride(480.f) // Rows start with a mark, 20 wide, before the text.
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(20.f, 0.f, 0.f, 0.f)[ MakePlayers() ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 26.f, 0.f, 0.f)[ Settings ]
				]
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ RatingChange.ToSharedRef() ]
		+ SOverlay::Slot()
		[
			// The status is last, so it stays put as notices come and go.
			MenuStyle::Info({
				{ TAttribute<FText>::CreateSPLambda(this, [this]() { return GetNotice(); }), MenuStyle::Accent },
				{ TAttribute<FText>::CreateSP(this, &SLobby::GetLastResult), MenuStyle::Dim },
				{ TAttribute<FText>::CreateSP(this, &SLobby::GetStatus) },
			})
		]);
}

TSharedRef<SWidget> SLobby::MakePlayers() const
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[ MenuStyle::Section(LOCTEXT("PlayersSection", "PLAYERS")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)[ MakePlayerRow(0) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)[ MakePlayerRow(1) ];
}

TSharedRef<SWidget> SLobby::MakeSettings()
{
	const TSharedRef<SMenuButton> Map = MakeSetting(LOCTEXT("MapSetting", "Map"),
		TAttribute<FText>::CreateSPLambda(this, [this]() { return USweepSnipeTravelSubsystem::GetMapTitle(GetMap()); }),
		FSimpleDelegate::CreateSP(this, &SLobby::ShowMaps));
	MapSetting = Map->GetFocusTarget();
	return SNew(SVerticalBox)
		.Visibility_Lambda([this]() { return IsHost() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
		+ SVerticalBox::Slot().AutoHeight().Padding(20.f, 0.f, 0.f, 6.f)[ MenuStyle::Section(LOCTEXT("SettingsSection", "MATCH SETTINGS")) ]
		+ SVerticalBox::Slot().AutoHeight()[ Map ]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeSetting(LOCTEXT("BotSetting", "Bot"), TAttribute<FText>::CreateSP(this, &SLobby::GetBotText), FSimpleDelegate::CreateSP(this, &SLobby::ChangeBot))
		];
}

TSharedRef<SWidget> SLobby::MakePlayerRow(int32 Slot) const
{
	return SNew(SBox).HeightOverride(56.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SBorder).BorderImage(MenuStyle::White()).Padding(14.f, 0.f).VAlign(VAlign_Center)
				.BorderBackgroundColor_Lambda([this, Slot]()
				{
					const ASweepSnipePlayerState* Player = GetPlayer(Slot);
					return FSlateColor(!Player ? OpenPlate : Player == GetMine() ? MyPlate : Plate);
				})
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Font(MenuStyle::Font(16)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
							.Text_Lambda([this, Slot]()
							{
								const ASweepSnipePlayerState* Player = GetPlayer(Slot);
								return Player ? FText::FromString(Player->GetPlayerName()) : LOCTEXT("OpenSlot", "Open");
							})
							.ColorAndOpacity_Lambda([this, Slot]() { return FSlateColor(GetPlayer(Slot) ? MenuStyle::Text : MenuStyle::Dim); })
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Font(MenuStyle::Font(11, false)).ColorAndOpacity(PlateLabel)
							.Text_Lambda([this, Slot]() { return GetPlayerTag(Slot); })
							.Visibility_Lambda([this, Slot]() { return GetPlayerTag(Slot).IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
					[
						SNew(SImage).Image(HudStyle::Brush("Speaker")).ColorAndOpacity(MenuStyle::Accent)
						// Hidden rather than collapsed, so nothing moves when they talk.
						.Visibility_Lambda([this, Slot]()
						{
							const ASweepSnipePlayerState* Player = GetPlayer(Slot);
							return Player && PlayerController.IsValid() && PlayerController->IsTalking(*Player) ? EVisibility::HitTestInvisible : EVisibility::Hidden;
						})
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
					[
						SNew(STextBlock).Font(MenuStyle::Font(14))
						.Text_Lambda([this, Slot]()
						{
							const ASweepSnipePlayerState* Player = GetPlayer(Slot);
							return !Player ? FText::GetEmpty() : IsChangingMap() || Player->IsChangingMap() ? LOCTEXT("IsLoading", "Loading") : Player->IsReady() ? LOCTEXT("IsReady", "Ready") : LOCTEXT("NotReady", "Not ready");
						})
						.ColorAndOpacity_Lambda([this, Slot]()
						{
							const ASweepSnipePlayerState* Player = GetPlayer(Slot);
							return FSlateColor(Player && Player->IsReady() ? MenuStyle::Accent : PlateLabel);
						})
					]
				]
			]
			// Their rating, and under it what the last match did to it. The cell stays without one, so the rows line up.
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(124.f)
				[
					SNew(SBorder).BorderImage(MenuStyle::White()).BorderBackgroundColor(RatingPlate).Padding(10.f, 0.f).VAlign(VAlign_Center)
					[
						SNew(SHorizontalBox)
						.Visibility_Lambda([this, Slot]() { return GetRating(Slot) ? EVisibility::HitTestInvisible : EVisibility::Hidden; })
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(SBox).WidthOverride(38.f).HeightOverride(38.f)
							[
								SNew(SImage).Image_Lambda([this, Slot]()
								{
									const TOptional<int32> Rating = GetRating(Slot);
									return Rating ? HudStyle::Brush(FPlayerRank::Of(*Rating).Icon) : FStyleDefaults::GetNoBrush();
								})
							]
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock).Font(MenuStyle::Font(16)).ColorAndOpacity(MenuStyle::Text)
								.Text_Lambda([this, Slot]()
								{
									const TOptional<int32> Rating = GetRating(Slot);
									return Rating ? FText::AsNumber(*Rating) : FText::GetEmpty();
								})
							]
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock).Font(MenuStyle::Font(11))
								.Text_Lambda([this, Slot]() { return FPlayerRank::ChangeText(GetRatingChange(Slot)); })
								.ColorAndOpacity_Lambda([this, Slot]() { return FSlateColor(GetRatingChange(Slot) < 0 ? MenuStyle::Error : MenuStyle::Accent); })
								.Visibility_Lambda([this, Slot]() { return GetRatingChange(Slot) == 0 ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
							]
						]
					]
				]
			]
		];
}

FText SLobby::GetPlayerTag(int32 Slot) const
{
	const ASweepSnipePlayerState* Player = GetPlayer(Slot);
	if (!Player)
	{
		return FText::GetEmpty();
	}
	if (Player == GetMine())
	{
		return Player->IsHost() ? LOCTEXT("YouHost", "you, host") : LOCTEXT("You", "you");
	}
	return Player->IsABot() ? LOCTEXT("Bot", "bot") : Player->IsHost() ? LOCTEXT("Host", "host") : FText::GetEmpty();
}

TOptional<int32> SLobby::GetRating(int32 Slot) const
{
	const ASweepSnipePlayerState* Player = GetPlayer(Slot);
	if (Player && Player == GetMine())
	{
		if (const TOptional<int64> Shown = RatingChange->GetShownRating())
		{
			return int32(*Shown);
		}
	}
	return Player ? Player->GetRating() : TOptional<int32>();
}

int32 SLobby::GetRatingChange(int32 Slot) const
{
	const ASweepSnipePlayerState* Player = GetPlayer(Slot);
	return !Player || (Player == GetMine() && RatingChange->IsCounting()) ? 0 : Player->GetRatingChange();
}

void SLobby::AddMainRows()
{
	AddButton(
		TAttribute<FText>::CreateSPLambda(this, [this]() { return GetMine() && GetMine()->IsReady() ? LOCTEXT("CancelReady", "Cancel ready") : LOCTEXT("ReadyUp", "Ready up"); }),
		FText::GetEmpty(),
		FSimpleDelegate::CreateSPLambda(this, [this]()
		{
			if (PlayerController.IsValid() && !IsChangingMap())
			{
				PlayerController->Server_SetReady(!GetMine()->IsReady());
			}
		}));
}

FText SLobby::GetMatchText() const
{
	const ASweepSnipeGameState* State = GetState();
	const FText Map = USweepSnipeTravelSubsystem::GetMapTitle(GetMap());
	const FText Match = State ? FText::Format(State->IsMatchmade() ? LOCTEXT("LobbyRated", "{0}, rated duel to {1}") : LOCTEXT("LobbyMatch", "{0}, duel to {1}"), Map, State->GetKillsToWin()) : Map;
	const FString Code = Travel.IsValid() ? Travel->GetJoinCode() : FString();
	return Code.IsEmpty() ? Match : FText::Format(LOCTEXT("LobbyMatchCode", "{0}. Join code {1}"), Match, FText::FromString(Code));
}

FText SLobby::GetBotText() const
{
	const ASweepSnipeGameState* State = GetState();
	if (!State || State->GetBots() == 0)
	{
		return LOCTEXT("NoBot", "None");
	}
	switch (State->GetBotDifficulty())
	{
	case EBotDifficulty::Easy: return LOCTEXT("Easy", "Easy");
	case EBotDifficulty::Hard: return LOCTEXT("Hard", "Hard");
	default: return LOCTEXT("Normal", "Normal");
	}
}

void SLobby::ShowMaps()
{
	ShowPage(LOCTEXT("ChangeMap", "Change map"), [this]()
	{
		const FPlayableMap* Current = USweepSnipeSettings::Get().FindMap(GetMap());
		for (const FPlayableMap& Map : USweepSnipeSettings::Get().Maps)
		{
			AddButton(Map.DisplayName, &Map == Current ? LOCTEXT("CurrentMap", "You're here") : Map.Description, FSimpleDelegate::CreateSPLambda(this, [this, Path = Map.Map.GetLongPackageName()]()
			{
				ShowMain();
				const ASweepSnipePlayerState* Players[] = { GetPlayer(0), GetPlayer(1) };
				if (IsChangingMap() || Algo::AnyOf(Players, [](const ASweepSnipePlayerState* Player) { return Player && Player->IsChangingMap(); }))
				{
					SetNotice(LOCTEXT("StillLoading", "You can change the map again once everyone has loaded this one."));
				}
				else
				{
					PlayerController->Server_ChangeMap(Path); // Nothing happens for the current one.
				}
			}));
		}
	});
}

void SLobby::ChangeBot()
{
	const ASweepSnipeGameState* State = GetState();
	if (!State || !PlayerController.IsValid())
	{
		return;
	}
	const bool bBot = State->GetBots() == 0 || State->GetBotDifficulty() != EBotDifficulty::Hard;
	const EBotDifficulty Next = State->GetBots() == 0 || !bBot ? EBotDifficulty::Easy : EBotDifficulty(int32(State->GetBotDifficulty()) + 1);
	PlayerController->Server_SetBot(bBot, Next);
}

const ASweepSnipeGameState* SLobby::GetState() const
{
	const UWorld* World = PlayerController.IsValid() ? PlayerController->GetWorld() : nullptr;
	return World ? World->GetGameState<ASweepSnipeGameState>() : nullptr;
}

bool SLobby::IsChangingMap() const
{
	return !GetState() || !GetMine() || PlayerController->GetWorld()->IsInSeamlessTravel();
}

FString SLobby::GetMap() const
{
	UWorld* World = PlayerController.IsValid() ? PlayerController->GetWorld() : nullptr;
	if (!World)
	{
		return FString();
	}
	return World->IsInSeamlessTravel() ? GEngine->SeamlessTravelHandlerForWorld(World).GetDestinationMapName() : World->GetOutermost()->GetName();
}

FSlateColor SLobby::GetCover()
{
	const double Now = FPlatformTime::Seconds();
	if (IsChangingMap())
	{
		ChangingTime = Now;
	}
	const float FadeSeconds = USweepSnipeSettings::Get().LoadingScreenFadeSeconds;
	const float Opacity = FadeSeconds > 0.f ? 1.f - FMath::Min(1.f, float((Now - ChangingTime) / FadeSeconds)) : float(ChangingTime == Now);
	return MenuStyle::Background.CopyWithNewOpacity(Opacity);
}

const ASweepSnipePlayerState* SLobby::GetPlayer(int32 Slot) const
{
	if (const ASweepSnipeGameState* State = GetState())
	{
		for (const APlayerState* Player : State->PlayerArray)
		{
			const ASweepSnipePlayerState* Duelist = Cast<ASweepSnipePlayerState>(Player);
			if (Duelist && Duelist->GetDuelSlot() == Slot)
			{
				return Duelist;
			}
		}
	}
	else if (PlayerController.IsValid())
	{
		// While the map changes the players are here without it.
		for (TActorIterator<ASweepSnipePlayerState> It(PlayerController->GetWorld()); It; ++It)
		{
			if (It->GetDuelSlot() == Slot)
			{
				return *It;
			}
		}
	}
	return nullptr;
}

const ASweepSnipePlayerState* SLobby::GetMine() const
{
	return PlayerController.IsValid() ? PlayerController->GetPlayerState<ASweepSnipePlayerState>() : nullptr;
}

bool SLobby::IsHost() const
{
	if (GetMine())
	{
		bWasHost = GetMine()->IsHost();
	}
	return bWasHost;
}

FText SLobby::GetLastResult() const
{
	const FDuelResult Result = GetState() ? GetState()->GetLastResult() : FDuelResult();
	return Result.IsSet()
		? FText::Format(LOCTEXT("LastResult", "Last match: {0} beat {1}, {2} to {3}"), FText::FromString(Result.Winner), FText::FromString(Result.Loser), Result.WinnerKills, Result.LoserKills)
		: FText::GetEmpty();
}

FText SLobby::GetStatus() const
{
	if (IsChangingMap())
	{
		return FText::Format(LOCTEXT("LoadingMap", "Loading {0}"), USweepSnipeTravelSubsystem::GetMapTitle(GetMap()));
	}
	const ASweepSnipePlayerState* Mine = GetMine();
	const ASweepSnipePlayerState* Other = GetPlayer(0) == Mine ? GetPlayer(1) : GetPlayer(0);
	if (!Other && GetState()->IsMatchmade())
	{
		return LOCTEXT("OpponentGone", "Your opponent isn't here. If they don't come, leave and search again");
	}
	if (!Other)
	{
		return LOCTEXT("WaitingForOpponent", "Waiting for an opponent to join");
	}
	if (Other->IsChangingMap())
	{
		return FText::Format(LOCTEXT("TheyLoad", "{0} is still loading the map"), FText::FromString(Other->GetPlayerName()));
	}
	const bool bReady = Mine && Mine->IsReady();
	const float Left = GetState()->GetPhaseTimeLeft();
	if (Left > 0.f)
	{
		return FText::Format(bReady ? LOCTEXT("TheyHave", "{0} has {1} s to get ready") : LOCTEXT("YouHave", "{0} is ready. Get ready within {1} s, or you'll be removed"),
			FText::FromString(Other->GetPlayerName()), FMath::CeilToInt(Left));
	}
	return bReady
		? FText::Format(LOCTEXT("WaitingForThem", "Waiting for {0}"), FText::FromString(Other->GetPlayerName()))
		: LOCTEXT("StartsWhenReady", "The match starts once you're both ready");
}

#undef LOCTEXT_NAMESPACE

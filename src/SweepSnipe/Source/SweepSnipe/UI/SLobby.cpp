// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SLobby.h"
#include "Algo/AnyOf.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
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
	// Behind a free place.
	const FLinearColor OpenPlate(0.02f, 0.03f, 0.04f, 0.6f);
}

void SLobby::Construct(const FArguments& InArgs)
{
	PlayerController = InArgs._PlayerController;
	const TSharedRef<SWidget> Menu = MakeRows();
	const TSharedRef<SWidget> Teams = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ MenuStyle::MakePanel(MakeTeam(0)) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, MenuStyle::CardGap, 0.f, 0.f)[ MenuStyle::MakePanel(MakeTeam(1)) ];
	// What the host sets for the match, or what's open instead.
	const TSharedRef<SWidget> Options = SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SVerticalBox)
			.Visibility_Lambda([this]() { return IsHost() && !IsSideOpen() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
			+ SVerticalBox::Slot().AutoHeight()[ MenuStyle::MakePanel(MakeMaps()) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, MenuStyle::CardGap, 0.f, 0.f)[ MenuStyle::MakePanel(MakeRules()) ]
		]
		+ SOverlay::Slot()[ MakeSideRows() ];
	MenuStyle::LinkColumn(Menu, EUINavigation::Right, [this]()
	{
		const TSharedPtr<SWidget> Option = GetOptionFocus();
		return Option ? Option : GetTeamFocus();
	});
	MenuStyle::LinkColumn(Options, EUINavigation::Left, [this]() { return GetOptionRowFocus(); });
	MenuStyle::LinkColumn(Options, EUINavigation::Right, [this]() { return GetTeamFocus(); });
	MenuStyle::LinkColumn(Teams, EUINavigation::Left, [this]()
	{
		const TSharedPtr<SWidget> Option = GetOptionFocus();
		return Option ? Option : GetRowFocus();
	});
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
	Build(InArgs._Travel, Tell(&ASweepSnipePlayerController::Leave),
		SNew(SOverlay)
		+ SOverlay::Slot()[ SNew(SImage).Image(MenuStyle::White()).ColorAndOpacity_Lambda([this]() { return GetCover(); }) ]
		+ SOverlay::Slot()[ MenuStyle::SideFade(1030.f) ]
		+ SOverlay::Slot()
		[
			MenuStyle::TopBar(MenuStyle::Title(
				TAttribute<FText>::CreateSPLambda(this, [this]() { return IsMatchmade() ? LOCTEXT("LobbyTitle", "DUEL LOBBY") : LOCTEXT("MatchLobbyTitle", "LOBBY"); }),
				TAttribute<FText>::CreateSP(this, &SLobby::GetMatchText)))
		]
		+ SOverlay::Slot().VAlign(VAlign_Top).Padding(MenuStyle::Side, MenuStyle::Top, MenuStyle::Side, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(MenuStyle::CardWidth)[ Menu ]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(20.f, 0.f, 0.f, 0.f)
			[
				SNew(SBox).WidthOverride(930.f)
				[
					SNew(SHorizontalBox)
					// Half the room there is, but for 4:3 screens, where the teams give way: their rows have space to spare.
					+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(459.f)[ Options ] ]
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(MenuStyle::CardGap, 0.f, 0.f, 0.f)[ Teams ]
				]
			]
		]
		+ SOverlay::Slot()[ MakeExits() ]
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

TSharedRef<SWidget> SLobby::MakeTeam(int32 Team)
{
	const TSharedRef<SVerticalBox> Column = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)[ MenuStyle::Section(ASweepSnipeGameState::GetTeamText(Team).ToUpper(), HudStyle::TeamColor(Team)) ];
	for (int32 Row = 0; Row < MaxTeamSize; ++Row)
	{
		Column->AddSlot().AutoHeight().Padding(0.f, 2.f)
		[
			SNew(SBox)
			.Visibility_Lambda([this, Row]() { return Row > 0 && IsMatchmade() ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible; })
			[
				MakePlayerRow({ Team, Row })
			]
		];
	}
	const TSharedRef<SMenuButton> Join = SNew(SMenuButton)
		.Label(FText::Format(LOCTEXT("JoinTeam", "Join {0}"), ASweepSnipeGameState::GetTeamText(Team)))
		// Hidden rather than collapsed, so nothing below moves.
		.Visibility_Lambda([this, Team]() { return IsMatchmade() ? EVisibility::Collapsed : CanJoin(Team) ? EVisibility::Visible : EVisibility::Hidden; })
		.OnClicked(FSimpleDelegate::CreateSPLambda(this, [this, Team]()
		{
			if (PlayerController.IsValid() && !IsChangingMap())
			{
				PlayerController->Server_SetTeam(Team);
				const TSharedPtr<SWidget> Next = GetFirstFocus(); // This row goes away.
				if (Next)
				{
					FSlateApplication::Get().SetAllUserFocus(Next, EFocusCause::SetDirectly);
				}
			}
		}));
	JoinRows[Team] = Join->GetFocusTarget();
	Column->AddSlot().AutoHeight()[ Join ];
	return Column;
}

TSharedRef<SMenuButton> SLobby::MakeBotRow(int32 Team)
{
	return SNew(SMenuButton)
		.Label(Team == 0 ? LOCTEXT("RedBots", "Red bots") : LOCTEXT("BlueBots", "Blue bots"))
		.Value_Lambda([this, Team]() { return FText::AsNumber(GetBots(Team)); })
		.OnStep_Lambda([this, Team](int32 Step)
		{
			if (PlayerController.IsValid() && !IsChangingMap())
			{
				const int32 Room = MaxTeamSize - CountHumans(Team);
				PlayerController->Server_SetBots(Team, (GetBots(Team) + Step + Room + 1) % (Room + 1));
			}
		});
}

TSharedRef<SWidget> SLobby::MakeRules()
{
	auto Read = [this]() { return GetState(); };
	const TSharedRef<SMenuButton> Kills = SNew(SMenuButton)
		.Label(LOCTEXT("KillsToWin", "Kills to win"))
		.Value_Lambda([Read]()
		{
			const ASweepSnipeGameState* State = Read();
			return !State ? FText::GetEmpty() : State->GetHostKillsToWin() > 0 ? FText::AsNumber(State->GetHostKillsToWin())
				: FText::Format(LOCTEXT("KillsBySize", "{0}, by team size"), State->GetKillsToWin());
		})
		.OnStep_Lambda([this, Read](int32 Step)
		{
			// The first is for a number that goes by the size of the teams.
			static const TArray<int32> Choices = { 0, 1, 3, 5, 10, 15, 20, 25, 30, 40, MaxKillsToWin };
			if (Read() && !IsChangingMap())
			{
				const int32 Now = FMath::Max(0, Choices.Find(Read()->GetHostKillsToWin()));
				PlayerController->Server_SetKillsToWin(Choices[(Now + Step + Choices.Num()) % Choices.Num()]);
			}
		});
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ MenuStyle::Section(LOCTEXT("RulesSection", "MATCH")) ]
		+ SVerticalBox::Slot().AutoHeight()[ Kills ]
		+ SVerticalBox::Slot().AutoHeight()[ MakeBotRow(0) ]
		+ SVerticalBox::Slot().AutoHeight()[ MakeBotRow(1) ]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SMenuButton)
			.Label(LOCTEXT("BotDifficulty", "Bots play"))
			.Value_Lambda([Read]()
			{
				switch (Read() ? Read()->GetBotDifficulty() : EBotDifficulty::Normal)
				{
				case EBotDifficulty::Easy: return LOCTEXT("EasyBots", "Easy");
				case EBotDifficulty::Hard: return LOCTEXT("HardBots", "Hard");
				default: return LOCTEXT("NormalBots", "Normal");
				}
			})
			.OnStep_Lambda([this, Read](int32 Step)
			{
				if (Read() && !IsChangingMap())
				{
					constexpr int32 Count = int32(EBotDifficulty::Hard) + 1;
					PlayerController->Server_SetBotDifficulty(EBotDifficulty((int32(Read()->GetBotDifficulty()) + Step + Count) % Count));
				}
			})
		];
}

TSharedRef<SWidget> SLobby::MakeMaps()
{
	const TSharedRef<SVerticalBox> Maps = SNew(SVerticalBox);
	for (const FPlayableMap& Map : USweepSnipeSettings::Get().Maps)
	{
		const FString Path = Map.Map.GetLongPackageName();
		const TSharedRef<SMenuButton> Row = SNew(SMenuButton).Label(Map.DisplayName).Detail(Map.Description).Picture(HudStyle::MapPicture(Map.Map))
			.IsCurrent_Lambda([this, Path]() { return GetMap() == Path; })
			.OnClicked(FSimpleDelegate::CreateSPLambda(this, [this, Path]() { ChangeMap(Path); }));
		Maps->AddSlot().AutoHeight()[ Row ];
		if (!FirstMap.IsValid())
		{
			FirstMap = Row->GetFocusTarget();
		}
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ MenuStyle::Section(LOCTEXT("MapsSection", "MAP")) ]
		+ SVerticalBox::Slot().AutoHeight()[ Maps ];
}

TSharedRef<SWidget> SLobby::MakePlayerRow(FPlace Place) const
{
	return SNew(SBox).HeightOverride(MenuStyle::PlayerRowHeight)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SBorder).BorderImage(MenuStyle::White()).Padding(MenuStyle::RowPadding, 0.f, 14.f, 0.f).VAlign(VAlign_Center)
				.BorderBackgroundColor_Lambda([this, Place]()
				{
					const ASweepSnipePlayerState* Player = GetPlayer(Place);
					return FSlateColor(!Player ? OpenPlate : HudStyle::TeamRow(Place.Team, Player == GetMine()));
				})
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Font(MenuStyle::Font(16)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
							.Text_Lambda([this, Place]()
							{
								const ASweepSnipePlayerState* Player = GetPlayer(Place);
								return Player ? FText::FromString(Player->GetPlayerName()) : LOCTEXT("OpenSlot", "Open");
							})
							.ColorAndOpacity_Lambda([this, Place]() { return FSlateColor(GetPlayer(Place) ? MenuStyle::Text : MenuStyle::Dim); })
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Font(MenuStyle::Font(11, false)).ColorAndOpacity(MenuStyle::Text)
							.Text_Lambda([this, Place]() { return GetPlayerTag(Place); })
							.Visibility_Lambda([this, Place]() { return GetPlayerTag(Place).IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
					[
						SNew(SImage).Image(HudStyle::Brush("Speaker")).ColorAndOpacity(MenuStyle::Accent)
						// Hidden rather than collapsed, so nothing moves when they talk.
						.Visibility_Lambda([this, Place]()
						{
							const ASweepSnipePlayerState* Player = GetPlayer(Place);
							return Player && PlayerController.IsValid() && PlayerController->IsTalking(*Player) ? EVisibility::HitTestInvisible : EVisibility::Hidden;
						})
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
					[
						SNew(STextBlock).Font(MenuStyle::Font(14))
						.Text_Lambda([this, Place]()
						{
							const ASweepSnipePlayerState* Player = GetPlayer(Place);
							return !Player ? FText::GetEmpty() : IsChangingMap() || Player->IsChangingMap() ? LOCTEXT("IsLoading", "Loading") : Player->IsReady() ? LOCTEXT("IsReady", "Ready") : LOCTEXT("NotReady", "Not ready");
						})
						.ColorAndOpacity_Lambda([this, Place]()
						{
							const ASweepSnipePlayerState* Player = GetPlayer(Place);
							return FSlateColor(Player && Player->IsReady() ? FLinearColor::White : FLinearColor(1.f, 1.f, 1.f, 0.75f));
						})
					]
				]
			]
			// Their rating, and under it what the last match did to it. The cell stays without one, so the rows line up.
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(MenuStyle::RatingWidth)
				[
					SNew(SBorder).BorderImage(MenuStyle::White()).BorderBackgroundColor(MenuStyle::RatingPlate).Padding(10.f, 0.f).VAlign(VAlign_Center)
					[
						SNew(SHorizontalBox)
						.Visibility_Lambda([this, Place]() { return GetRating(Place) ? EVisibility::HitTestInvisible : EVisibility::Hidden; })
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(SBox).WidthOverride(MenuStyle::RankIconSize).HeightOverride(MenuStyle::RankIconSize)
							[
								SNew(SImage).Image_Lambda([this, Place]()
								{
									const TOptional<int32> Rating = GetRating(Place);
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
								.Text_Lambda([this, Place]()
								{
									const TOptional<int32> Rating = GetRating(Place);
									return Rating ? FText::AsNumber(*Rating) : FText::GetEmpty();
								})
							]
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock).Font(MenuStyle::Font(11))
								.Text_Lambda([this, Place]() { return FPlayerRank::ChangeText(GetRatingChange(Place)); })
								.ColorAndOpacity_Lambda([this, Place]() { return FSlateColor(GetRatingChange(Place) < 0 ? MenuStyle::Error : MenuStyle::Accent); })
								.Visibility_Lambda([this, Place]() { return GetRatingChange(Place) == 0 ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
							]
						]
					]
				]
			]
		];
}

FText SLobby::GetPlayerTag(FPlace Place) const
{
	const ASweepSnipePlayerState* Player = GetPlayer(Place);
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

TOptional<int32> SLobby::GetRating(FPlace Place) const
{
	const ASweepSnipePlayerState* Player = GetPlayer(Place);
	if (Player && Player == GetMine())
	{
		if (const TOptional<int64> Shown = RatingChange->GetShownRating())
		{
			return int32(*Shown);
		}
	}
	return Player ? Player->GetRating() : TOptional<int32>();
}

int32 SLobby::GetRatingChange(FPlace Place) const
{
	const ASweepSnipePlayerState* Player = GetPlayer(Place);
	return !Player || (Player == GetMine() && RatingChange->IsCounting()) ? 0 : Player->GetRatingChange();
}

void SLobby::AddMainRows()
{
	AddRow(SNew(SMenuButton).Look(EMenuButtonLook::Card)
		.Label_Lambda([this]() { return GetMine() && GetMine()->IsReady() ? LOCTEXT("CancelReady", "Cancel ready") : LOCTEXT("ReadyUp", "Ready up"); })
		.OnClicked(FSimpleDelegate::CreateSPLambda(this, [this]()
		{
			if (PlayerController.IsValid() && !IsChangingMap())
			{
				PlayerController->Server_SetReady(!GetMine()->IsReady());
			}
		})));
	const TSharedRef<SMenuButton> Options = SNew(SMenuButton).Look(EMenuButtonLook::Card).Label(LOCTEXT("MatchOptions", "Match options"))
		.IsCurrent_Lambda([this]() { return !IsSideOpen(); })
		.Visibility_Lambda([this]() { return IsHost() ? EVisibility::Visible : EVisibility::Collapsed; })
		.OnClicked(FSimpleDelegate::CreateSPLambda(this, [this]()
		{
			CloseSide();
			FSlateApplication::Get().SetAllUserFocus(OptionsRow.Pin(), EFocusCause::SetDirectly);
		}));
	OptionsRow = Options->GetFocusTarget();
	AddRow(Options);
}

FText SLobby::GetMatchText() const
{
	const ASweepSnipeGameState* State = GetState();
	const FText Map = USweepSnipeTravelSubsystem::GetMapTitle(GetMap());
	const FText Match = State ? FText::Format(State->IsMatchmade() ? LOCTEXT("LobbyRated", "{0}, rated duel to {1}") : State->HasTeammates() ? LOCTEXT("LobbyTeams", "{0}, teams to {1}") : LOCTEXT("LobbyMatch", "{0}, duel to {1}"), Map, State->GetKillsToWin()) : Map;
	const FString Code = Travel.IsValid() ? Travel->GetJoinCode() : FString();
	return Code.IsEmpty() ? Match : FText::Format(LOCTEXT("LobbyMatchCode", "{0}. Join code {1}"), Match, FText::FromString(Code));
}

void SLobby::ChangeMap(const FString& Map)
{
	SetNotice(FText::GetEmpty());
	if (Map == GetMap())
	{
		return;
	}
	TArray<const ASweepSnipePlayerState*> Players = GetTeam(0);
	Players.Append(GetTeam(1));
	if (IsChangingMap() || Algo::AnyOf(Players, [](const ASweepSnipePlayerState* Player) { return Player->IsChangingMap(); }))
	{
		SetNotice(LOCTEXT("StillLoading", "You can change the map again once everyone has loaded this one."));
		return;
	}
	PlayerController->Server_ChangeMap(Map);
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

TArray<const ASweepSnipePlayerState*> SLobby::GetTeam(int32 Team) const
{
	if (const ASweepSnipeGameState* State = GetState())
	{
		return State->GetTeamPlayers(Team);
	}
	TArray<const ASweepSnipePlayerState*> Players;
	if (PlayerController.IsValid())
	{
		// While the map changes the players are here without it.
		for (TActorIterator<ASweepSnipePlayerState> It(PlayerController->GetWorld()); It; ++It)
		{
			if (It->GetDuelSlot() != INDEX_NONE && It->GetTeam() == Team)
			{
				Players.Add(*It);
			}
		}
		Players.Sort([](const ASweepSnipePlayerState& A, const ASweepSnipePlayerState& B) { return A.GetDuelSlot() < B.GetDuelSlot(); });
	}
	return Players;
}

const ASweepSnipePlayerState* SLobby::GetPlayer(FPlace Place) const
{
	const TArray<const ASweepSnipePlayerState*> Players = GetTeam(Place.Team);
	return Players.IsValidIndex(Place.Row) ? Players[Place.Row] : nullptr;
}

bool SLobby::IsMatchmade() const
{
	return GetState() && GetState()->IsMatchmade();
}

int32 SLobby::CountHumans(int32 Team) const
{
	return GetTeam(Team).FilterByPredicate([](const ASweepSnipePlayerState* Player) { return !Player->IsABot(); }).Num();
}

bool SLobby::CanJoin(int32 Team) const
{
	return GetMine() && GetMine()->GetTeam() != Team && CountHumans(Team) < MaxTeamSize && !IsMatchmade();
}

int32 SLobby::GetBots(int32 Team) const
{
	return GetState() ? FMath::Clamp(GetState()->GetWantedBots(Team), 0, MaxTeamSize - CountHumans(Team)) : 0;
}

TSharedPtr<SWidget> SLobby::GetTeamFocus() const
{
	return CanJoin(0) ? JoinRows[0].Pin() : CanJoin(1) ? JoinRows[1].Pin() : nullptr;
}

TSharedPtr<SWidget> SLobby::GetOptionRowFocus() const
{
	return !IsSideOpen() && IsHost() ? OptionsRow.Pin() : GetRowFocus();
}

TSharedPtr<SWidget> SLobby::GetOptionFocus() const
{
	return IsSideOpen() ? GetSideFocus() : IsHost() ? FirstMap.Pin() : nullptr;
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
	if (Result.IsSet() && Result.Winner.IsEmpty())
	{
		return FText::Format(LOCTEXT("LastTeamResult", "Last match: {0} won, {1} to {2}"), ASweepSnipeGameState::GetTeamText(Result.WinnerTeam), Result.WinnerKills, Result.LoserKills);
	}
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
	const TArray<const ASweepSnipePlayerState*> Teams[NumTeams] = { GetTeam(0), GetTeam(1) };
	if (IsMatchmade() && Teams[0].Num() + Teams[1].Num() < 2)
	{
		return LOCTEXT("OpponentGone", "Your opponent isn't here. If they don't come, leave and search again");
	}
	// Whoever is still to get ready, but for this player.
	TArray<const ASweepSnipePlayerState*> Others;
	for (const TArray<const ASweepSnipePlayerState*>& Team : Teams)
	{
		for (const ASweepSnipePlayerState* Player : Team)
		{
			if (Player->IsChangingMap())
			{
				return FText::Format(LOCTEXT("TheyLoad", "{0} is still loading the map"), FText::FromString(Player->GetPlayerName()));
			}
			if (Player != Mine && !Player->IsReady())
			{
				Others.Add(Player);
			}
		}
	}
	for (int32 Team = 0; Team < NumTeams; ++Team)
	{
		if (!Teams[Team].IsEmpty())
		{
			continue;
		}
		return Teams[1 - Team].Num() > 1 ? FText::Format(LOCTEXT("EmptyTeam", "{0} needs a player"), ASweepSnipeGameState::GetTeamText(Team))
			: IsHost() ? LOCTEXT("WaitingForOpponentHost", "Waiting for someone to join. You can also play against bots") : LOCTEXT("WaitingForOpponent", "Waiting for an opponent to join");
	}
	const bool bReady = Mine && Mine->IsReady();
	const float Left = GetState()->GetPhaseTimeLeft();
	if (Left > 0.f && !bReady && Others.IsEmpty())
	{
		return FText::Format(LOCTEXT("YouHave", "Everyone else is ready. Get ready within {0} s, or you'll be removed"), FMath::CeilToInt(Left));
	}
	if (Left > 0.f && bReady && Others.Num() == 1)
	{
		return FText::Format(LOCTEXT("TheyHave", "{0} has {1} s to get ready"), FText::FromString(Others[0]->GetPlayerName()), FMath::CeilToInt(Left));
	}
	if (!bReady)
	{
		return LOCTEXT("StartsWhenReady", "The match starts once everyone is ready");
	}
	return Others.Num() == 1 ? FText::Format(LOCTEXT("WaitingForThem", "Waiting for {0}"), FText::FromString(Others[0]->GetPlayerName()))
		: Others.IsEmpty() ? FText::GetEmpty() : FText::Format(LOCTEXT("WaitingForSome", "Waiting for {0} players to get ready"), Others.Num());
}

#undef LOCTEXT_NAMESPACE

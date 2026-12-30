// Copyright Epic Games, Inc. All Rights Reserved.

#include "Engine/Engine.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/Player.h"
#include "Engine/VoiceChannel.h"
#include "Game/SweepSnipeDuelGameMode.h"
#include "Misc/AutomationTest.h"
#include "Net/OnlineEngineInterface.h"
#include "Net/VoiceDataCommon.h"
#include "Player/PlayerVoiceComponent.h"
#include "Player/SweepSnipePlayerController.h"
#include "Tests/TestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace SweepSnipe;

namespace SweepSnipeVoiceSenderTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	FUniqueNetIdRepl MakeId(const TCHAR* Name)
	{
		return FUniqueNetIdRepl(UOnlineEngineInterface::Get()->CreateUniquePlayerIdWrapper(Name));
	}

	/** Two people in a duel's lobby, where everyone hears everyone. */
	struct FLobby
	{
		SweepSnipeTests::FTestWorld Test{ ASweepSnipeDuelGameMode::StaticClass() };
		ASweepSnipePlayerController* Players[2];

		FLobby()
		{
			for (int32 Index = 0; Index < 2; ++Index)
			{
				Players[Index] = Test.World->SpawnActor<ASweepSnipePlayerController>();
				Players[Index]->Player = NewObject<UPlayer>(Players[Index]);
				Players[Index]->PlayerState->SetUniqueId(MakeId(Index == 0 ? TEXT("Player0") : TEXT("Player1")));
				Test.World->GetAuthGameMode()->PostLogin(Players[Index]);
				Players[Index]->Server_SetHearsVoice_Implementation(true);
				Players[Index]->MuteList.bHasVoiceHandshakeCompleted = true;
			}
		}
	};

	/** Speech that says it's from whoever we like, as a modified client could send. */
	class FClaimedPacket : public FVoicePacket
	{
	public:
		explicit FClaimedPacket(FUniqueNetIdPtr InSender) : Sender(MoveTemp(InSender)) {}

		virtual uint16 GetTotalPacketSize() override { return 0; }
		virtual uint16 GetBufferSize() override { return 0; }
		virtual FUniqueNetIdPtr GetSender() override { return Sender; }
		virtual bool IsReliable() override { return false; }
		virtual void Serialize(FArchive& Ar) override {}

	private:
		FUniqueNetIdPtr Sender;
	};
}

using namespace SweepSnipeVoiceSenderTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeVoiceSenderTest, "SweepSnipe.Voice.Sender", TestFlags)
bool FSweepSnipeVoiceSenderTest::RunTest(const FString& Parameters)
{
	FLobby Lobby;
	const FUniqueNetIdRepl Ids[] = { MakeId(TEXT("Player0")), MakeId(TEXT("Player1")) };
	const FUniqueNetIdRepl Stranger = MakeId(TEXT("Stranger"));
	const ASweepSnipePlayerController* Speaker = Lobby.Players[0];
	TestTrue(TEXT("Everyone may speak as themselves"), Voice::IsFrom(&*Ids[0], Speaker) && Voice::IsFrom(&*Ids[1], Lobby.Players[1]));
	TestFalse(TEXT("But not as their opponent"), Voice::IsFrom(&*Ids[1], Speaker));
	TestFalse(TEXT("Nor as someone who isn't there"), Voice::IsFrom(&*Stranger, Speaker));
	TestFalse(TEXT("Nor as nobody"), Voice::IsFrom(nullptr, Speaker));
	TestFalse(TEXT("Nor before they have joined"), Voice::IsFrom(&*Ids[0], nullptr));

	// A player's own game chooses their id, so it can be a copy.
	Lobby.Players[0]->PlayerState->SetUniqueId(Ids[1]);
	TestFalse(TEXT("Joining with an opponent's id doesn't help"), Voice::IsFrom(&*Ids[1], Speaker));
	TestFalse(TEXT("Nobody could tell whose voice it is"), Voice::IsFrom(&*Ids[1], Lobby.Players[1]));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeVoiceForwardingTest, "SweepSnipe.Voice.Forwarding", TestFlags)
bool FSweepSnipeVoiceForwardingTest::RunTest(const FString& Parameters)
{
	// The driver the game really uses, by its config.
	TArray<FNetDriverDefinition> Definitions = GEngine->NetDriverDefinitions.FilterByPredicate([](const FNetDriverDefinition& Definition) { return Definition.DefName == NAME_GameNetDriver; });
	if (!TestEqual(TEXT("One driver for matches"), Definitions.Num(), 1))
	{
		return false;
	}
	UClass* DriverClass = LoadClass<UNetDriver>(nullptr, *Definitions[0].DriverClassName.ToString());
	UClass* EngineClass = LoadClass<UNetDriver>(nullptr, TEXT("/Script/OnlineSubsystemUtils.IpNetDriver"));
	UClass* ConnectionClass = LoadClass<UNetConnection>(nullptr, TEXT("/Script/OnlineSubsystemUtils.IpConnection"));
	if (!TestTrue(TEXT("The driver is ours"), DriverClass && EngineClass && ConnectionClass && DriverClass != EngineClass && DriverClass->IsChildOf(EngineClass)))
	{
		return false;
	}
	const UNetDriver* Ours = DriverClass->GetDefaultObject<UNetDriver>();
	const UNetDriver* Engines = EngineClass->GetDefaultObject<UNetDriver>();
	TestEqual(TEXT("It keeps the settings of the engine's: timeout"), Ours->ConnectionTimeout, 30.f);
	TestEqual(TEXT("First timeout"), Ours->InitialConnectTimeout, 30.f);
	TestEqual(TEXT("Tick rate"), Ours->GetNetServerMaxTickRate(), Engines->GetNetServerMaxTickRate());
	TestEqual(TEXT("Client rate"), Ours->MaxClientRate, Engines->MaxClientRate);
	TestEqual(TEXT("Connections"), Ours->NetConnectionClassName, Engines->NetConnectionClassName);

	FLobby Lobby;
	UNetDriver* Driver = NewObject<UNetDriver>(GetTransientPackage(), DriverClass);
	FChannelDefinition VoiceDefinition;
	VoiceDefinition.ChannelName = NAME_Voice;
	VoiceDefinition.StaticChannelIndex = 1;
	Driver->ChannelDefinitionMap.Add(NAME_Voice, VoiceDefinition);
	UNetConnection* Connections[2];
	UVoiceChannel* Channels[2];
	for (int32 Index = 0; Index < 2; ++Index)
	{
		Connections[Index] = NewObject<UNetConnection>(GetTransientPackage(), ConnectionClass);
		Connections[Index]->Driver = Driver;
		Connections[Index]->PlayerController = Lobby.Players[Index];
		Channels[Index] = NewObject<UVoiceChannel>(GetTransientPackage());
		Channels[Index]->Connection = Connections[Index];
		Connections[Index]->Channels.SetNumZeroed(2);
		Connections[Index]->Channels[1] = Channels[Index];
		Driver->ClientConnections.Add(Connections[Index]);
	}
	auto Send = [&](int32 From, const TCHAR* As) { Driver->ReplicateVoicePacket(MakeShared<FClaimedPacket>(MakeId(As).GetUniqueNetId()), Connections[From]); };

	Send(0, TEXT("Player0"));
	TestEqual(TEXT("A player's own voice goes to the other"), Channels[1]->VoicePackets.Num(), 1);
	TestEqual(TEXT("And not back to them"), Channels[0]->VoicePackets.Num(), 0);
	Send(1, TEXT("Player1"));
	TestEqual(TEXT("The other way too"), Channels[0]->VoicePackets.Num(), 1);

	Send(0, TEXT("Player1"));
	Send(0, TEXT("Stranger"));
	Driver->ReplicateVoicePacket(MakeShared<FClaimedPacket>(nullptr), Connections[0]);
	Driver->ReplicateVoicePacket(nullptr, Connections[0]);
	TestEqual(TEXT("A voice under another name goes nowhere"), Channels[1]->VoicePackets.Num(), 1);
	Send(0, TEXT("Player0"));
	TestEqual(TEXT("Their own still does"), Channels[1]->VoicePackets.Num(), 2);

	// Apart, as the driver never really opened them and would fail to close them.
	Driver->ClientConnections.Empty();
	for (UNetConnection* Connection : Connections)
	{
		Connection->Channels.Empty();
		Connection->PlayerController = nullptr;
		Connection->Driver = nullptr;
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

using System.Text.RegularExpressions;
using Microsoft.Extensions.Logging.Abstractions;

namespace MatchService.Tests;

public class MatchmakerTests
{
	const string Ann = "76561198000000001", Bob = "76561198000000002", Cat = "76561198000000003";

	class FakeHost : IServerHost
	{
		public List<(string Code, MatchRequest Request, string? Player, CancellationToken Cancel)> Started { get; } = [];
		public List<string> Cancelled { get; } = [];
		/// <summary>What starting a server gives.</summary>
		public Func<string, Task<Match>> Start { get; set; } = code => Task.FromResult(new Match(code, MatchStatus.Starting));
		public MatchStatus? Status { get; set; } = MatchStatus.Starting;

		public Task<Match> StartAsync(string code, MatchRequest request, string? player, CancellationToken cancel)
		{
			Started.Add((code, request, player, cancel));
			return Start(code);
		}

		public Task<Match?> FindAsync(string code, CancellationToken cancel) =>
			Task.FromResult(Status is { } status ? new Match(code, status, status == MatchStatus.Ready ? "1.2.3.4:7777" : null) : null);

		public Task<bool> CancelAsync(string code, CancellationToken cancel)
		{
			Cancelled.Add(code);
			return Task.FromResult(true);
		}
	}

	class Ratings : IResultStore
	{
		public Dictionary<string, long> Known { get; } = [];
		public bool IsDown { get; set; }

		public Task AddAsync(MatchResult result, CancellationToken cancel, IReadOnlyList<Place>? places = null) => Task.CompletedTask;
		public Task<IReadOnlyList<PlayRegion>> GetRegionsAsync(CancellationToken cancel) => throw new NotSupportedException();

		public Task<IReadOnlyList<RankedPlayer>> GetRankingAsync(CancellationToken cancel) => throw new NotSupportedException();

		public Task<PlayerStats> GetStatsAsync(long account, CancellationToken cancel) => IsDown
			? Task.FromException<PlayerStats>(new StoreUnavailableException(new Exception()))
			: Task.FromResult(PlayerStats.None with { Rating = Known.GetValueOrDefault($"{account}", Rating.Start) });
		public Task<IReadOnlyList<PastMatch>> GetHistoryAsync(long account, CancellationToken cancel) => throw new NotSupportedException();
		public Task<(DateTimeOffset EndedAt, bool HasReplay)?> FindMatchAsync(Guid match, CancellationToken cancel) => throw new NotSupportedException();
		public Task AddReplayAsync(Guid match, int version, int bytes, CancellationToken cancel) => throw new NotSupportedException();
		public Task<IReadOnlyList<Clip>> GetClipsAsync(long account, CancellationToken cancel) => throw new NotSupportedException();
		public Task AddClipAsync(long account, ClipRequest clip, CancellationToken cancel) => throw new NotSupportedException();
		public Task<Guid?> DeleteClipAsync(long account, Guid clip, CancellationToken cancel) => throw new NotSupportedException();
	}

	readonly FakeHost host = new();
	readonly Ratings ratings = new();
	readonly Clock clock = new();
	readonly Matchmaker matchmaker;

	public MatchmakerTests() => matchmaker = new(new MatchmakingOptions(), host, clock, NullLogger<Matchmaker>.Instance, ratings);

	string Search(string? player) => matchmaker.Start(player).Search.Id;
	SearchStatus? StatusOf(string id) => matchmaker.Find(id)?.Status;

	/// <summary>Time passes, with these games asking all along.</summary>
	void Run(int seconds, params string[] ids)
	{
		for (var second = 0; second < seconds; ++second)
		{
			clock.Advance(1);
			foreach (var id in ids)
			{
				matchmaker.Find(id);
			}
			matchmaker.Tick();
		}
	}

	[Fact]
	public void BringsTwoPlayersToTheSameServer()
	{
		var ann = Search(Ann);
		Run(1, ann);
		Assert.Equal(SearchStatus.Searching, StatusOf(ann));
		var bob = Search(Bob);
		Run(3, ann, bob);
		Assert.Equal((SearchStatus.Starting, SearchStatus.Starting), (StatusOf(ann), StatusOf(bob)));
		var (code, request, player, _) = Assert.Single(host.Started);
		Assert.Equal(($"{Ann},{Bob}", null), (request.MatchedPlayers, player));
		Assert.Contains(request.Map, new MatchmakingOptions().Maps);
		host.Status = MatchStatus.Ready;
		Run(2, ann, bob);
		Assert.Equal(new SearchState(ann, SearchStatus.Ready, code, "1.2.3.4:7777"), matchmaker.Find(ann));
		Assert.Equal(new SearchState(bob, SearchStatus.Ready, code, "1.2.3.4:7777"), matchmaker.Find(bob));
		// They're in the match, and no longer ask.
		Run(20);
		Assert.Null(matchmaker.Find(ann));
		Assert.Empty(host.Cancelled);
	}

	[Fact]
	public void WithoutAccountsAnyoneMayJoin()
	{
		var ids = new[] { Search(null), Search(null) };
		Run(1, ids);
		Assert.Equal("anyone", Assert.Single(host.Started).Request.MatchedPlayers);
	}

	[Theory]
	[InlineData(100, 1)]
	[InlineData(300, 20)]
	[InlineData(2000, 60)]
	public void WaitsLongerForAWorseMatch(int gap, int seconds)
	{
		ratings.Known[Bob] = Rating.Start + gap;
		var ids = new[] { Search(Ann), Search(Bob) };
		Run(seconds - 1, ids);
		Assert.Empty(host.Started);
		Run(1, ids);
		Assert.Single(host.Started);
	}

	[Fact]
	public void WhoeverHasWaitedLongestGetsTheClosest()
	{
		ratings.Known[Bob] = 1290;
		ratings.Known[Cat] = 1190;
		var ann = Search(Ann);
		clock.Advance(1);
		var bob = Search(Bob);
		var cat = Search(Cat);
		Run(1, ann, bob, cat);
		Assert.Equal($"{Ann},{Cat}", Assert.Single(host.Started).Request.MatchedPlayers);
		Assert.Equal(SearchStatus.Searching, StatusOf(bob));
	}

	[Fact]
	public void TheLongerWaitCounts()
	{
		ratings.Known[Bob] = 3000;
		var ann = Search(Ann);
		Run(60, ann);
		var bob = Search(Bob);
		Run(1, ann, bob);
		Assert.Single(host.Started);
	}

	[Fact]
	public void WithoutTheDatabaseItOnlyTakesLonger()
	{
		ratings.IsDown = true;
		var ids = new[] { Search(Ann), Search(Bob) };
		Run(59, ids);
		Assert.Empty(host.Started);
		Run(1, ids);
		Assert.Single(host.Started);
	}

	[Fact]
	public void PairsOnceTheDatabaseWakes()
	{
		ratings.IsDown = true;
		var ids = new[] { Search(Ann), Search(Bob) };
		Run(5, ids);
		ratings.IsDown = false;
		Run(10, ids);
		Assert.Single(host.Started);
	}

	[Theory]
	[InlineData(true)]
	[InlineData(false)]
	public void WhenOneGivesUpTheOtherGoesOnSearching(bool says)
	{
		var starting = new TaskCompletionSource<Match>();
		host.Start = _ => starting.Task;
		var ann = Search(Ann);
		Run(1, ann);
		var bob = Search(Bob);
		Run(1, ann, bob);
		if (says)
		{
			Assert.True(matchmaker.Stop(bob, out var unpaired));
			Assert.Null(unpaired);
		}
		Run(says ? 1 : 15, ann);
		Assert.Equal((SearchStatus.Searching, null), (StatusOf(ann), StatusOf(bob)));
		var first = Assert.Single(host.Started);
		Assert.True(first.Cancel.IsCancellationRequested);
		starting.SetResult(new Match(first.Code, MatchStatus.Starting));
		SpinWait.SpinUntil(() => host.Cancelled.Count > 0, 5000);
		Assert.Equal([first.Code], host.Cancelled);

		var cat = Search(Cat);
		Run(1, ann, cat);
		Assert.Equal($"{Ann},{Cat}", host.Started[1].Request.MatchedPlayers);
	}

	[Fact]
	public void APlayerSearchesOnce()
	{
		var old = Search(Ann);
		var (search, replacedUnpaired) = matchmaker.Start(Ann);
		Assert.True(replacedUnpaired);
		Run(60, search.Id);
		Assert.Null(StatusOf(old));
		Assert.Empty(host.Started);
		Assert.True(matchmaker.Stop(search.Id, out var unpaired));
		Assert.Equal(Ann, unpaired);
	}

	[Fact]
	public void WaitsForAFreeServer()
	{
		host.Start = _ => Task.FromException<Match>(new NoRoomException());
		var ids = new[] { Search(Ann), Search(Bob) };
		Run(9, ids);
		Assert.Single(host.Started);
		Assert.All(ids, id => Assert.Equal(SearchStatus.Full, StatusOf(id)));
		host.Start = code => Task.FromResult(new Match(code, MatchStatus.Ready, "1.2.3.4:7777"));
		Run(2, ids);
		Assert.All(ids, id => Assert.Equal(SearchStatus.Ready, StatusOf(id)));
	}

	[Theory]
	[InlineData(MatchStatus.Failed)]
	[InlineData(null)]
	public void GivesUpWhenServersDontStart(MatchStatus? status)
	{
		host.Status = status;
		var ids = new[] { Search(Ann), Search(Bob) };
		Run(5, ids);
		Assert.All(ids, id => Assert.Equal(SearchStatus.Starting, StatusOf(id)));
		Run(40, ids);
		Assert.Equal(3, host.Started.Count);
		Assert.All(ids, id => Assert.Equal(SearchStatus.Failed, StatusOf(id)));
	}

	/// <summary>A map it doesn't list is never played; one that isn't in the game would leave two players without a match.</summary>
	[Fact]
	public void KnowsTheGamesMaps()
	{
		var folder = AppContext.BaseDirectory;
		while (!File.Exists(Path.Combine(folder, "CLAUDE.md")))
		{
			folder = Path.GetDirectoryName(folder)!;
		}
		var packaged = Regex.Matches(File.ReadAllText(Path.Combine(folder, "src/SweepSnipe/Config/DefaultGame.ini")), @"\+MapsToCook=\(FilePath=""/Game/Maps/(\w+)""\)")
			.Select(map => map.Groups[1].Value).Where(map => map != "MainMenu");
		Assert.Equal(packaged.Order(), new MatchmakingOptions().Maps.Order());
	}
}

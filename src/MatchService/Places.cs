using System.Net;
using MaxMind.Db;

namespace MatchService;

/// <summary>Roughly where a player is, in degrees.</summary>
public readonly record struct Place(double Latitude, double Longitude);

/// <summary>Says roughly where an address on the internet is.</summary>
public interface IPlaceFinder
{
	/// <returns>Null if it isn't known, as for one on a private network.</returns>
	Place? Find(IPAddress address);
}

public class PlaceOptions
{
	/// <summary>DB-IP's City Lite, which scripts/server/get-places.ps1 downloads. Without the file nobody's place is known.</summary>
	public string Database { get; set; } = Path.Combine("Data", "places.mmdb");
}

/// <summary>
/// Looks addresses up in a file, so that they're told to nobody. It knows the city an address belongs to. To the degree, about
/// 100 km, is all we want to know.
/// </summary>
public sealed class PlaceFinder : IPlaceFinder, IDisposable
{
	readonly Reader? reader;

	public PlaceFinder(PlaceOptions options, ILogger<PlaceFinder> log)
	{
		var path = Path.Combine(AppContext.BaseDirectory, options.Database);
		if (File.Exists(path))
		{
			reader = new Reader(path, FileAccessMode.MemoryMapped); // Larger than what the service otherwise needs.
		}
		else
		{
			log.LogWarning("No {Path}: where players are isn't counted", path);
		}
	}

	public Place? Find(IPAddress address)
	{
		var found = reader?.Find<Dictionary<string, object>>(address.IsIPv4MappedToIPv6 ? address.MapToIPv4() : address);
		return found?.GetValueOrDefault("location") is Dictionary<string, object> location
			&& location.TryGetValue("latitude", out var latitude) && location.TryGetValue("longitude", out var longitude)
			? new Place(Math.Round(Convert.ToDouble(latitude)), Math.Round(Convert.ToDouble(longitude))) : null;
	}

	public void Dispose() => reader?.Dispose();
}

/// <summary>
/// Where the players of matches being played joined from, until a result comes. Only in memory, and never with a match's id:
/// after a restart those matches aren't counted.
/// </summary>
public class PlayerPlaces(IPlaceFinder finder, TimeProvider time)
{
	/// <summary>Longer than any server runs.</summary>
	static readonly TimeSpan MaxAge = TimeSpan.FromHours(5);

	readonly Dictionary<(string Code, long Account), (Place Place, DateTimeOffset At)> known = [];

	/// <summary>A player is about to join a match.</summary>
	public void Note(string code, long account, IPAddress? address)
	{
		var place = address is null ? null : finder.Find(address);
		lock (known)
		{
			foreach (var old in known.Where(entry => time.GetUtcNow() - entry.Value.At >= MaxAge).Select(entry => entry.Key).ToList())
			{
				known.Remove(old);
			}
			if (place is { } found)
			{
				known[(code, account)] = (found, time.GetUtcNow());
			}
			else
			{
				known.Remove((code, account));
			}
		}
	}

	/// <returns>Those that are known, which stay so: a server can have many matches between the same two.</returns>
	public IReadOnlyList<Place> Of(string code, MatchResult result)
	{
		lock (known)
		{
			return [.. result.Players.Where(player => player.AccountId is { } account && known.ContainsKey((code, account)))
				.Select(player => known[(code, player.AccountId!.Value)].Place)];
		}
	}
}

/// <summary>
/// The Earth in areas about 550 km high and wide. Each has a running average of where its players are, and nothing about who
/// they are.
/// </summary>
public static class PlayRegions
{
	const double Degrees = 5;
	/// <summary>Of bands around the Earth, from the south.</summary>
	const int Bands = (int)(180 / Degrees);

	/// <returns>The area's number, for PlayRegion.Id.</returns>
	public static int Of(Place place)
	{
		var band = Math.Clamp((int)Math.Floor((place.Latitude + 90) / Degrees), 0, Bands - 1);
		// Fewer around toward the poles, so that they stay about as wide.
		var around = Math.Max((int)Math.Round(360 / Degrees * Math.Cos(double.DegreesToRadians((band + 0.5) * Degrees - 90))), 1);
		var turn = (place.Longitude + 180) / 360;
		return band * 100 + Math.Min((int)((turn - Math.Floor(turn)) * around), around - 1);
	}

	/// <param name="count">How many places the average is of.</param>
	/// <returns>The average with one more. On the sphere, as plain degrees go wrong where 180 east meets 180 west.</returns>
	public static Place Average(Place average, long count, Place place)
	{
		var (x, y, z) = Point(average);
		var (toX, toY, toZ) = Point(place);
		(x, y, z) = (x * count + toX, y * count + toY, z * count + toZ);
		return new Place(double.RadiansToDegrees(Math.Atan2(z, Math.Sqrt(x * x + y * y))), double.RadiansToDegrees(Math.Atan2(y, x)));
	}

	static (double X, double Y, double Z) Point(Place place)
	{
		var (latitude, longitude) = (double.DegreesToRadians(place.Latitude), double.DegreesToRadians(place.Longitude));
		return (Math.Cos(latitude) * Math.Cos(longitude), Math.Cos(latitude) * Math.Sin(longitude), Math.Sin(latitude));
	}
}

/// <summary>A dot on the globe players see while they search.</summary>
/// <param name="Weight">How much is played there, from 0 to 1, the busiest area.</param>
public record GlobeDot(double Latitude, double Longitude, double Weight)
{
	/// <summary>Two people play each match, so with fewer it would show where one or two live.</summary>
	public const int MinPlayers = 5;
	public const int MaxDots = 200;

	/// <summary>Without the counts themselves: how much is played is ours to know.</summary>
	/// <param name="regions">The busiest first.</param>
	public static IReadOnlyList<GlobeDot> From(IReadOnlyList<PlayRegion> regions)
	{
		var shown = regions.Where(region => region.Players >= MinPlayers).Take(MaxDots).ToList();
		// By its logarithm, or all but the busiest would hardly show.
		return [.. shown.Select(region => new GlobeDot(Math.Round(region.Latitude, 1), Math.Round(region.Longitude, 1),
			Math.Round(Math.Log(1 + region.Players) / Math.Log(1 + shown[0].Players), 2)))];
	}
}

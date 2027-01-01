namespace MatchService.Tests;

public class PassSignerTests
{
	readonly PassSigner signer = new("secret");

	[Fact]
	public void EachMatchHasItsOwnKey()
	{
		Assert.Equal(signer.KeyFor("AAAA-2222"), new PassSigner("secret").KeyFor("AAAA-2222"));
		Assert.NotEqual(signer.KeyFor("AAAA-2222"), signer.KeyFor("BBBB-3333"));
		Assert.NotEqual(signer.KeyFor("AAAA-2222"), new PassSigner("other").KeyFor("AAAA-2222"));
	}

	/// <summary>The game's tests check the same pass with the same key (PlayerPassTests.cpp).</summary>
	[Fact]
	public void SignsAsTheGameExpects()
	{
		Assert.Equal("B3E083823F51170DC52D221D03D6C12C84EFAB9810C3C25F853753C6F7CAD3F2", signer.KeyFor("AAAA-2222"));
		Assert.Equal("76561198000000001-A506ABBE05E31785DB5B85B97A3772776408D98B", signer.Sign("AAAA-2222", "76561198000000001"));
		Assert.Equal("7EFDDC5667768582DE5C2086F79D8B31A29AD6F850264048DEC72FC8F36D4088", signer.TrafficKeyFor("AAAA-2222", "76561198000000001"));
	}

	[Fact]
	public void EachPlayerHasTheirOwnTrafficKeyInEachMatch()
	{
		Assert.NotEqual(signer.TrafficKeyFor("AAAA-2222", "1"), signer.TrafficKeyFor("AAAA-2222", "2"));
		Assert.NotEqual(signer.TrafficKeyFor("AAAA-2222", "1"), signer.TrafficKeyFor("BBBB-3333", "1"));
	}

	[Fact]
	public void HasNoKeysWithoutASecret()
	{
		Assert.False(new PassSigner("").IsEnabled);
		Assert.Throws<InvalidOperationException>(() => new PassSigner("").KeyFor("AAAA-2222"));
	}

	[Fact]
	public void KnowsResultsByTheirSignature()
	{
		var result = "{}"u8.ToArray();
		var signature = Convert.ToHexString(System.Security.Cryptography.HMACSHA1.HashData(System.Text.Encoding.ASCII.GetBytes(signer.KeyFor("AAAA-2222")), result));
		Assert.True(signer.IsSigned("AAAA-2222", result, signature));
		Assert.True(signer.IsSigned("AAAA-2222", result, signature.ToLowerInvariant()));
		Assert.False(signer.IsSigned("BBBB-3333", result, signature));
		Assert.False(signer.IsSigned("AAAA-2222", "{ }"u8, signature));
		Assert.All([null, "", signature[..^2], signature + "00", new string('x', 40)], bad => Assert.False(signer.IsSigned("AAAA-2222", result, bad)));
	}
}

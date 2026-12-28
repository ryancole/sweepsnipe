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
	}

	[Fact]
	public void HasNoKeysWithoutASecret()
	{
		Assert.False(new PassSigner("").IsEnabled);
		Assert.Throws<InvalidOperationException>(() => new PassSigner("").KeyFor("AAAA-2222"));
	}
}

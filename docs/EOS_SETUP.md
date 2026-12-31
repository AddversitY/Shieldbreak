# Internet join codes: Epic Online Services setup

**2026-12-30 · Disabled scaffold, uncompiled and untested in Unreal.** The flow below describes the design.
Confirm the items marked **[verify]** against the desktop's UE 5.8.4 installation before enabling EOS.

EOS is off by default. No account, key or config for it exists in this repository, and direct-address (LAN) play
doesn't use it.

## How it works

1. The host picks a match. The game signs in to EOS and creates a lobby carrying a random six-character code.
2. The host's match opens as a normal listen server, using Epic's peer-to-peer network driver.
3. A friend types the code. The game finds the lobby, joins it and connects to the host's EOS address.
4. Epic connects the two PCs directly if it can, and otherwise passes the traffic through its relay. Nobody
   opens a router port.

Codes use `ABCDEFGHJKMNPQRSTUVWXYZ23456789` (no I, L, O, 0 or 1). Lower case, spaces and dashes are accepted.
A code is a convenience, **not a password**: lobbies are searchable by anything using the game's EOS client.

| Piece | Where |
|---|---|
| Sign-in, lobby create/find/join, code handling | `Source/Shieldbreak/Online/ShieldbreakOnlineSession.{h,cpp}` |
| Travel, errors, the functions menus call | `UShieldbreakGameInstance` |

`IsJoinCodeAvailable()` is false, and the menu should hide join codes, unless all of these hold:

- `Shieldbreak.Build.cs` lists `OnlineSubsystem` and `OnlineSubsystemUtils`. Without them the feature compiles to nothing.
- `[OnlineSubsystem] DefaultPlatformService` is `EOS`.
- The `GameNetDriver` entry uses a `NetDriverEOS...` class.
- The EOS plugin starts with valid settings. A failed start is remembered until the game restarts.

## 1. Vincent: account and product (free)

Only Vincent should do this. It means accepting Epic's agreements in his name.

1. Sign in at <https://dev.epicgames.com/portal> and create an organization.
2. Create a product named Shieldbreak. Keep the sandbox and deployment it comes with; use a non-live one for testing.
3. In the product settings, create a **client policy**, then a **client** that uses it:
   - Start from the peer-to-peer preset, meant for untrusted game clients on players' PCs. **[verify name]**
   - It needs Connect (sign-in), Lobbies and P2P. Leave every other feature off.
   - Never use a trusted-server policy: anything shipped in the game can be extracted.
4. Note the Product ID, Sandbox ID, Deployment ID, Client ID and Client Secret.

Confirm the price and usage limits on Epic's own pages before relying on "free". Stop if anything asks for payment.

### Sign-in choice

| Option | For players | Notes |
|---|---|---|
| Epic account | A browser or overlay sign-in | Needs Epic Account Services, a brand review for public use and a privacy policy link **[verify]** |
| Device ID | No account | The better fit for quick codes. **[verify]** that the 5.8 Online Subsystem EOS plugin supports it; it may need extra code |

By default the game calls the plugin's automatic sign-in. To request a specific type, set `LoginType` (below).

## 2. Config

**Don't commit these values.** The repository is public and the desktop's `Config/DefaultEngine.ini` already has a
local edit that must stay. For a first test, put them in the desktop's untracked
`Saved/Config/WindowsEditor/Engine.ini` **[verify it is read, including the array lines]**. Packaged builds need a
separate decision on how the values get in.

Enable the plugin in the `.uproject` in a local test copy: `{ "Name": "OnlineSubsystemEOS", "Enabled": true }`.

```ini
[OnlineSubsystem]
DefaultPlatformService=EOS

[OnlineSubsystemEOS]
bEnabled=true

[/Script/OnlineSubsystemEOS.EOSSettings]
DefaultArtifactName=<ARTIFACT_NAME>
+Artifacts=(ArtifactName="<ARTIFACT_NAME>",ClientId="<CLIENT_ID>",ClientSecret="<CLIENT_SECRET>",ProductId="<PRODUCT_ID>",SandboxId="<SANDBOX_ID>",DeploymentId="<DEPLOYMENT_ID>",EncryptionKey="<64_HEX_CHARACTERS_YOU_GENERATE>")
; Epic account sign-in. False for a device-ID or other Connect-only sign-in.
bUseEAS=true
bUseEOSConnect=true

[/Script/Engine.Engine]
!NetDriverDefinitions=ClearArray
+NetDriverDefinitions=(DefName="GameNetDriver",DriverClassName="/Script/SocketSubsystemEOS.NetDriverEOSBase",DriverClassNameFallback="/Script/OnlineSubsystemUtils.IpNetDriver")
+NetDriverDefinitions=(DefName="DemoNetDriver",DriverClassName="/Script/Engine.DemoNetDriver",DriverClassNameFallback="/Script/Engine.DemoNetDriver")

[/Script/SocketSubsystemEOS.NetDriverEOSBase]
bIsUsingP2PSockets=true
; Same rates as [/Script/OnlineSubsystemUtils.IpNetDriver] in DefaultEngine.ini.
NetServerMaxTickRate=60
MaxClientRate=100000
MaxInternetClientRate=100000

; Optional, read by Shieldbreak: the plugin's credential type, e.g. accountportal. Empty = automatic sign-in.
[Shieldbreak.JoinCodes]
LoginType=
```

## 3. Check on the desktop

### Engine facts

- [Epic's UE 5.8 EOS setup](https://dev.epicgames.com/documentation/unreal-engine/online-subsystem-eos-plugin-in-unreal-engine?application_version=5.8)
  specifies the Engine.Engine section, NetDriverEOSBase, the IP fallback class and the P2P socket flag shown above.
- **`ClearArray`** removes the engine's default driver list. Compare with `BaseEngine.ini` first and keep any
  entry 5.8 adds.
- **Fallback.** Force a driver load failure in a local test copy. Confirm that the IP fallback works for LAN
  and that the game closes the unusable lobby and clears its code.
- **Passthrough.** The EOS driver can also run as plain IP internally. The game can't detect that; it shows up as
  a code that is found but never connects.
- **Connect string.** The code accepts only addresses that start with `EOS:`.
- **Lobby settings.** Confirm that lobbies don't require a bucket ID and that search by `SBJOINCODE` works.
- **Host migration.** If the host quits, check that the lobby closes and isn't handed to another player.

### LAN play with EOS switched on

This is the main risk of turning EOS on. With the EOS driver, an ordinary `?listen` match may listen for
peer-to-peer connections instead of IP, so **Host Match could stop accepting LAN joins**. Adding `?bIsLanMatch` to
the ordinary Host Match URL is believed to keep it on IP **[verify]**. Never add it to a join-code match.

Before enabling EOS in any shared build, rerun `Tools/TestArenaNetwork.ps1`, `Tools/Test4v4Network.ps1` and
`Tools/TestConnectionRecovery.ps1` with the EOS config on.

### Test order

1. EOS off: build, self-test and the three network scripts give the same results as before.
2. EOS on: sign-in succeeds, a code appears, and the lobby shows in the Developer Portal.
3. Two PCs with **different EOS users** on one network join by code. Two copies on one PC may share an identity.
4. Two PCs on **different internet connections**. Only this one shows that internet play works.
5. Failures: wrong code, full match, host quits, no internet, a different game version. Each should return to a
   usable menu, and the Join box must never show an `EOS:` address.
6. The code still works after the host changes map, and disappears after leaving the match.

## 4. Privacy review before any public use

This is a list of questions, not legal advice.

- **What Epic receives.** Expect at least an EOS user ID, IP address, device and session details. Read Epic's
  current terms for the full list, storage and retention.
- **What other players receive.** A direct connection reveals each player's IP address to the other. EOS has a
  relay-only mode that avoids this, at some cost in delay. Decide which to use, and check how 5.8 sets it.
- **What we publish.** The code itself plus whatever the plugin adds. Shieldbreak attaches no name or computer name.
  Check the lobby in the portal for extras.
- **Logs.** Shieldbreak doesn't log codes, tokens or EOS addresses, but the engine may log connection addresses.
  Look through logs before sharing them.
- **Player notice.** Decide on a privacy policy, consent wording, age requirements and how to handle deletion
  requests.
- **Secrets.** Never commit the Client Secret or paste it into chats, logs or screenshots. If it leaks, replace the
  client in the portal.

## Known gaps

- Lobby details have no version check. A mismatched build fails at connection with the usual version message.
- Sign-in waits up to 120 seconds and each later step up to 30. There is no cancel button; hosting or joining
  another way cancels it.
- If creating a lobby times out but then succeeds late, it can stay listed until the next join-code attempt or
  until the game closes.

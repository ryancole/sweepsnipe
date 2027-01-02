# syntax=docker/dockerfile:1
# The dedicated server as a small Linux image. Build it with scripts/server/build.ps1; the context is the repository root.
#
# The first stage uses Epic's engine image, whose engine can build Server targets (the launcher's can't). It's private to
# GitHub accounts linked to an Epic one, and mustn't be redistributed: only the second stage is ever pushed.

ARG ENGINE_IMAGE=ghcr.io/epicgames/unreal-engine:dev-slim-5.9.0
FROM ${ENGINE_IMAGE} AS build
ARG CONFIGURATION=Shipping
COPY --chown=ue4:ue4 src/SweepSnipe /home/ue4/project
RUN /home/ue4/UnrealEngine/Engine/Build/BatchFiles/RunUAT.sh BuildCookRun \
		-project=/home/ue4/project/SweepSnipe.uproject -noP4 -utf8output -unattended \
		-platform=Linux -server -noclient -serverconfig=${CONFIGURATION} \
		-build -cook -stage -pak -iostore -compressed -nodebuginfo \
		-archive -archivedirectory=/home/ue4/dist

# For reading where it crashed, on this machine only: build.ps1 takes them out.
FROM scratch AS symbols
COPY --from=build /home/ue4/project/Binaries/Linux/SweepSnipeServer*.debug /home/ue4/project/Binaries/Linux/SweepSnipeServer*.sym /

FROM ubuntu:22.04
# Unreal refuses to run as root.
RUN useradd --create-home --uid 1000 server
COPY --from=build --chown=server:server /home/ue4/dist/LinuxServer /opt/server
COPY --chmod=755 scripts/server/entrypoint.sh /entrypoint.sh
USER server
EXPOSE 7777/udp
ENTRYPOINT ["/entrypoint.sh"]

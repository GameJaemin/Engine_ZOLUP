#include "TraversalComponent.h"

namespace {
float Distance3(const Vector3 &a, const Vector3 &b) {
  return PrototypeMath::Length(a - b);
}
// Which mouth a player at `position` uses. A crawl passage is symmetric: the
// side of its midpoint the player stands on picks the mouth, so either end
// works the same way. Ladders/bars keep their landing-distance rule.
bool EntersFromEnd(const TraversalLink &link, const Vector3 &position) {
  if (link.kind == TraversalKind::Bar)
    return false;
  if (link.kind == TraversalKind::Crawl) {
    Vector3 axis = link.end - link.start;
    axis.y = 0.f;
    if (axis.Dot(axis) > 1e-6f)
      return (position - (link.start + link.end) * .5f).Dot(axis) > 0.f;
  }
  return Distance3(position, link.end + link.exitOffset) <
         Distance3(position, link.start);
}
// The trigger box already decided the player may use the passage, so the
// crawl starts on the passage line level with the player (snapped sideways
// onto it; the Crawl_Enter pose covers the step), clamped to the player's own
// half so it never jumps backward past the mouth or across the middle. Only
// the crawl-height space there has to be free, not a sweep from beside it.
std::optional<std::pair<float, Vector3>>
CrawlStart(const TraversalLink &link, const Vector3 &player, bool fromEnd,
           const PrototypeConfig &config, const GameplaySpace *space) {
  const auto axis = link.end - link.start;
  const float length = (std::max)(axis.Length(), .001f);
  const float projected =
      (player - link.start).Dot(axis) / (std::max)(axis.Dot(axis), .001f);
  const float from = fromEnd ? std::clamp(projected, .5f, 1.f)
                             : std::clamp(projected, 0.f, .5f);
  const float align = (std::min)(config.playerRadius, length * .25f);
  for (float offset : {0.f, align * .5f, align}) {
    const float progress =
        std::clamp(from + (fromEnd ? -offset : offset) / length, 0.f, 1.f);
    const auto position = Vector3::Lerp(link.start, link.end, progress);
    if (!space || space->IsFree(position, config.playerRadius, 75.f))
      return std::pair{progress, position};
  }
  return {};
}
} // namespace

bool TraversalComponent::SeparatesInteraction(const Vector3 &player,
                                             const Vector3 &target,
                                             float bodyHeight) const {
  for (const auto &link : links) {
    if (link.kind != TraversalKind::Crawl)
      continue;
    Vector3 axis = link.end - link.start;
    axis.y = 0;
    const float length = axis.Length();
    if (length < .001f)
      continue;
    axis = axis / length;
    const Vector3 middle = (link.start + link.end) * .5f;
    if (std::abs(player.y - middle.y) > bodyHeight)
      continue;
    const float from = (player - middle).Dot(axis);
    const float to = (target - middle).Dot(axis);
    if (from * to >= 0)
      continue;
    const float fraction = from / (from - to);
    const Vector3 crossing = player + (target - player) * fraction;
    const Vector3 side{-axis.z, 0, axis.x};
    const float halfWidth=(std::max)(link.width*.5f,100.f);
    const bool atMouth=std::abs((player-middle).Dot(side))<=halfWidth &&
                       std::abs(from)<=length*.5f+link.width;
    // It is a routing barrier, not a sight ray through the low opening.
    // A shelf height or a slightly sunken pickup must not bypass it.
    if (atMouth || std::abs((crossing - middle).Dot(side)) <= halfWidth)
      return true;
  }
  return false;
}

std::optional<TraversalCameraShot>
TraversalComponent::GetCameraShot(const Vector3 &playerPosition) const {
  if (!UsesFixedCamera()) {
    return std::nullopt;
  }
  const TraversalLink &link = links[active];
  TraversalCameraShot shot{link.cameraPosition, link.cameraTarget,
                           link.cameraFov};
  if(link.authoredFixedCamera)return shot;
  if (link.kind == TraversalKind::Ladder) {
    // 오르기/내리기 모두 사다리 정면을 향하고 카메라는 그 반대편에 둔다.
    shot.target = playerPosition + Vector3{0.0f, link.cameraFollowHeight, 0.0f};
    shot.position =
        shot.target - PrototypeMath::Direction(link.ladderFacingYaw) *
                          link.ladderCameraDistance;
    shot.framingHeight = 140.0f;
  }
  if (link.kind == TraversalKind::Crawl && link.cameraAlongPassage) {
    const Vector3 entry = reverse ? link.end : link.start;
    const Vector3 exit = reverse ? link.start : link.end;
    Vector3 travel = exit - entry;
    travel.y = 0.0f;
    const float length = travel.Length();
    if (length > 0.001f) {
      travel = travel / length;
      // Behind the crawling player, looking along the passage. The blend pulls
      // the camera in from the player, so walls never come between them.
      shot.target = playerPosition + Vector3{0.0f, 60.0f, 0.0f};
      shot.position = playerPosition - travel * link.passageCameraDistance +
                      Vector3{0.0f, link.passageCameraHeight, 0.0f};
      // Pulled in close (a wall over the mouth), widen the view to keep the
      // whole crawling doll in the picture.
      shot.framingHeight = 110.0f;
    }
  }
  return shot;
}

int TraversalComponent::Find(const Vector3 &position, float yaw,
                             const GameplaySpace *space) const {
  int selected = -1;
  float best = -2.0f;
  for (std::size_t index = 0; index < links.size(); ++index) {
    const TraversalLink &link = links[index];
    const bool fromEnd = EntersFromEnd(link, position);
    const Vector3 target =
        fromEnd ? (link.kind == TraversalKind::Crawl ? link.end
                                                     : link.end + link.exitOffset)
                : link.start;
    const Vector3 delta = target - position;
    const float distance = Distance3(position, target);
    if (distance > link.width) {
      continue;
    }
    if (space && distance > 1.0f &&
        space->CameraDistance(position + Vector3{0.0f, 60.0f, 0.0f},
                              delta / distance, distance,
                              0.0f) < distance - 5.0f) {
      continue;
    }
    const float horizontal = PrototypeMath::Distance(position, target);
    Vector3 facingDirection = delta / (std::max)(horizontal, 0.001f);
    if (link.kind == TraversalKind::Crawl) {
      const Vector3 direction =
          fromEnd ? link.start - link.end : link.end - link.start;
      facingDirection =
          direction /
          (std::max)(PrototypeMath::Distance(link.start, link.end), 0.001f);
    }
    const float facing =
        horizontal < 35.0f ? 1.0f
                           : facingDirection.Dot(PrototypeMath::Direction(yaw));
    const float score = facing - distance / 1000.0f;
    if (facing > 0.1f && score > best) {
      best = score;
      selected = static_cast<int>(index);
    }
  }
  return selected;
}

std::optional<float>
TraversalComponent::CrawlEntryFacing(int index, const Vector3 &position,
                                     const Vector3 &view,
                                     float maxDegrees) const {
  if (index < 0 || index >= static_cast<int>(links.size()) ||
      links[index].kind != TraversalKind::Crawl)
    return std::nullopt;
  const TraversalLink &link = links[index];
  // Same mouth as CanBegin/Begin: the travel direction from that mouth is
  // where the player is going, so that is where the view must point.
  const bool fromEnd = EntersFromEnd(link, position);
  Vector3 travel = fromEnd ? link.start - link.end : link.end - link.start;
  travel.y = 0.0f;
  const float length = travel.Length();
  Vector3 look{view.x, 0.0f, view.z};
  const float lookLength = look.Length();
  if (length < 0.001f || lookLength < 0.001f)
    return std::nullopt;
  const float facing = (look / lookLength).Dot(travel / length);
  if (facing < std::cos(std::clamp(maxDegrees, 5.0f, 89.0f) * 0.01745329252f))
    return std::nullopt;
  return facing;
}

bool TraversalComponent::CanBegin(int index, const PlayerMoveComponent &player,
                                  const PrototypeConfig &config,
                                  const GameplaySpace *space) const {
  if (IsActive() || player.GetMode() != PlayerMode::Moving || index < 0 ||
      index >= static_cast<int>(links.size())) {
    return false;
  }
  const TraversalLink &link = links[index];
  if (link.kind == TraversalKind::Bar && stamina <= 0.0f) {
    return false;
  }
  const bool fromEnd = EntersFromEnd(link, player.GetPosition());
  // A crawl passage's reach is its placed trigger box, checked by the
  // interaction selection; here only its chosen mouth must be enterable.
  if (link.kind == TraversalKind::Crawl)
    return CrawlStart(link, player.GetPosition(), fromEnd, config, space).has_value();
  const Vector3 entry = fromEnd ? link.end + link.exitOffset : link.start;
  return Distance3(player.GetPosition(), entry) <= link.width;
}

bool TraversalComponent::Begin(int index, PlayerMoveComponent &player,
                               const PrototypeConfig &config,
                               const GameplaySpace *space) {
  if (!CanBegin(index, player, config, space))
    return false;
  const TraversalLink &link = links[index];
  const bool fromEnd = EntersFromEnd(link, player.GetPosition());
  const Vector3 entry = fromEnd ? link.end + link.exitOffset : link.start;
  float initialProgress = fromEnd ? 1.f : 0.f;
  Vector3 initialPosition =
      link.kind == TraversalKind::Bar || fromEnd ? link.end : entry;
  if (link.kind == TraversalKind::Crawl) {
    const auto start = CrawlStart(link, player.GetPosition(), fromEnd, config, space);
    if (!start)
      return false;
    initialProgress = start->first;
    initialPosition = start->second;
  }
  active = index;
  reverse = fromEnd;
  progress = initialProgress;
  targetProgress = progress;
  lastFoot = -1;
  stumbleTime = 0.0f;
  slips = 0;
  turnedBack = false;
  sinceFoot = 10.0f;
  stamina = (std::min)(stamina, config.hangDuration);
  floor = config.FloorAt(entry.y);
  player.SetMode(link.kind == TraversalKind::Ladder  ? PlayerMode::Ladder
                 : link.kind == TraversalKind::Crawl ? PlayerMode::Crawling
                                                     : PlayerMode::Hanging);
  if (link.kind == TraversalKind::Crawl) {
    const Vector3 direction =
        (fromEnd ? link.start - link.end : link.end - link.start);
    player.SetYaw(std::atan2(direction.x, direction.z) * 57.2957795f);
  } else if (link.kind == TraversalKind::Ladder) {
    player.SetYaw(link.ladderFacingYaw);
  }
  player.Teleport(initialPosition);
  return true;
}

bool TraversalComponent::PassThrough(PlayerMoveComponent &player,
                                     const GameplaySpace &space,
                                     const PrototypeConfig &config) {
  if (!IsActive() || links[active].kind != TraversalKind::Crawl) {
    return false;
  }
  const TraversalLink &link = links[active];
  const Vector3 entryPosition = player.GetPosition();
  const float entryProgress = progress;
  progress = targetProgress = reverse ? 0.0f : 1.0f;
  player.Teleport(reverse ? link.start : link.end);
  if (Leave(player, space, config)) {
    lastFoot = -1;
    return true;
  }
  // The far end is blocked: stay at the entrance and crawl as before.
  progress = targetProgress = entryProgress;
  player.Teleport(entryPosition);
  return false;
}

bool TraversalComponent::Leave(PlayerMoveComponent &player,
                               const GameplaySpace &space,
                               const PrototypeConfig &config) {
  if (!IsActive()) {
    return false;
  }
  const TraversalLink &link = links[active];
  Vector3 landing =
      link.kind == TraversalKind::Bar ? link.start : player.GetPosition();
  // 통로 안에서는 해제해도 서지 않는다. 양 끝의 안전한 외부 지점에서만
  // 이탈한다.
  if (link.kind == TraversalKind::Crawl) {
    if (progress > 0.0001f && progress < 0.9999f) {
      return false;
    }
    landing = progress < 0.5f ? link.start : link.end;
    const auto outward =
        progress < .5f ? link.start - link.end : link.end - link.start;
    const auto direction = outward / (std::max)(outward.Length(), .001f);
    bool safe = false;
    // Authored ends can still overlap the low crawl-only volume (a mouth placed
    // a little inside it). Continue crawling a short, swept distance into the
    // room before standing.
    for (float distance : {0.f, config.playerRadius * .25f,
                           config.playerRadius * .5f, config.playerRadius,
                           config.playerRadius * 2.f, config.playerRadius * 3.f}) {
      const auto candidate = landing + direction * distance;
      if (space.IsFree(candidate, config.playerRadius, config.playerHeight) &&
          space.CanTraverse(player.GetPosition(), candidate,
                            config.playerRadius, 75.f)) {
        landing = candidate;
        safe = true;
        break;
      }
    }
    if (!safe)
      return false;
  }
  // 사다리 중간에서는 낙하시키지 않는다. 안전한 양 끝에서만 놓을 수 있다.
  if (link.kind == TraversalKind::Ladder) {
    if (progress > 0.08f && progress < 0.92f) {
      return false;
    }
    landing = progress < 0.5f ? link.start : link.end + link.exitOffset;
  }
  if (!space.IsFree(landing, config.playerRadius, config.playerHeight)) {
    return false;
  }
  player.SetMode(PlayerMode::Moving);
  player.Teleport(landing);
  active = -1;
  speed = 0.0f;
  return true;
}

void TraversalComponent::Step(const PrototypeCommand &command, float deltaTime,
                              const PrototypeConfig &config,
                              const GameplaySpace &space,
                              PlayerMoveComponent &player) {
  mistake = false;
  mistakeFoot = -1;
  speed = 0.0f;
  if (!IsActive()) {
    if (player.GetMode() == PlayerMode::Moving) {
      stamina = (std::min)(config.hangDuration,
                           stamina + config.gripRecoverRate * deltaTime);
    }
    return;
  }
  const TraversalLink &link = links[active];
  if (link.kind == TraversalKind::Ladder) {
    player.SetYaw(link.ladderFacingYaw);
  }
  stumbleTime = (std::max)(0.0f, stumbleTime - deltaTime);
  if (link.kind == TraversalKind::Bar) {
    stamina = (std::max)(0.0f, stamina - deltaTime);
    if (stamina <= 0.0f) {
      if (Leave(player, space, config)) {
        player.SetMode(PlayerMode::Fallen);
        mistake = true;
      }
    }
    return;
  }
  sinceFoot += deltaTime;
  const float length = Distance3(link.start, link.end);
  if (length < 1.0f) {
    Leave(player, space, config);
    return;
  }
  const Vector3 before = player.GetPosition();
  const float previousProgress = progress;
  // v5 4.0·4.4: a crawl passage is entered with T and crawled automatically.
  // Foot keys do nothing inside (no step, no stumble, no mistake sound).
  const bool autoCrawl = link.kind == TraversalKind::Crawl;
  for (int foot : autoCrawl ? std::vector<int>{} : command.feet) {
    if (foot == lastFoot) {
      mistakeFoot = foot;
      if (link.kind == TraversalKind::Ladder) {
        ++slips;
        targetProgress =
            (std::max)(0.0f, targetProgress - config.ladderSlip / length);
        mistake = mistake || slips >= static_cast<int>(config.ladderNoiseCount);
      } else {
        stumbleTime = config.stumbleTime;
        mistake = true;
      }
    } else if (link.kind == TraversalKind::Ladder) {
      targetProgress +=
          (reverse ? -config.ladderStep : config.ladderStep) / length;
    }
    lastFoot = foot;
    sinceFoot = 0.0f;
  }
  if (autoCrawl) {
    // CrawlSpeed (v5 8.1; the value is still to be set by design) drives it.
    progress += (reverse ? -1.0f : 1.0f) * config.crawlSpeed * deltaTime / length;
  }
  targetProgress = std::clamp(targetProgress, 0.0f, 1.0f);
  if (link.kind == TraversalKind::Ladder) {
    progress +=
        std::clamp(targetProgress - progress, -300.0f * deltaTime / length,
                   300.0f * deltaTime / length);
  }
  progress = std::clamp(progress, 0.0f, 1.0f);
  const Vector3 next = Vector3::Lerp(link.start, link.end, progress);
  if (link.kind == TraversalKind::Ladder ||
      space.IsFree(next, config.playerRadius, 75.0f)) {
    player.Teleport(next);
  } else {
    progress = previousProgress;
    // Something blocks the passage itself: crawl back out instead of waiting
    // forever (input is locked while crawling).
    if (autoCrawl)
      TurnBack(player);
  }
  speed = Distance3(player.GetPosition(), before) / deltaTime;
  const bool reached = reverse ? progress <= 0.0f : progress >= 1.0f;
  if (reached && !Leave(player, space, config) && autoCrawl) {
    // No room to stand at this mouth: go back to the one the player came in by.
    TurnBack(player);
  }
}

bool TraversalComponent::TurnBack(PlayerMoveComponent &player) {
  if (!IsActive() || links[active].kind != TraversalKind::Crawl || turnedBack)
    return false;
  turnedBack = true;
  reverse = !reverse;
  const TraversalLink &link = links[active];
  const Vector3 direction = reverse ? link.start - link.end : link.end - link.start;
  player.SetYaw(std::atan2(direction.x, direction.z) * 57.2957795f);
  return true;
}

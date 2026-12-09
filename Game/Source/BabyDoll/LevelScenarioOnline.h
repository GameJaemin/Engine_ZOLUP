// Included by BabyDollOnline.cpp. Reuses the existing reliable, fragmented host
// snapshots.
std::vector<std::uint8_t> BabyDollApplication::CaptureScenarioOnline() const {
  PrototypeCheckpoint live;
  live.playerPosition = player->GetPosition();
  live.facingYaw = player->GetYaw();
  live.playerLastFoot = player->GetLastFoot();
  live.monster = brain->Capture();
  live.monsterPosition = brain->GetPosition();
  live.heart = heart->Capture();
  live.progress = progress;
  live.hands = inventory->Capture();
  live.soundSequence = hearing->GetSequence();
  live.contentRevision = online->fingerprint;
  live.scenarioState = levelScenario->Encode();
  live.gameplay = CaptureContentGameplay();
  live.tables.clear();
  for (auto *t : tables)
    live.tables.push_back(t->Capture());
  live.props = physicsProps.Capture(*world);
  NetWriter w;
  w.U32(5);
  WriteLongText(w, EncodePrototypeCheckpoint(live));
  WriteLongText(w, EncodePrototypeCheckpoint(checkpoint));
  w.U8(static_cast<std::uint8_t>(player->GetMode()));
  w.F32(player->GetSpeed());
  w.U8(player->IsStumbling());
  w.Put<std::int32_t>(occupiedTable);
  w.Put<std::int32_t>(deaths);
  for (float v :
       {gameTime, clearTime, caughtTime, exitTime, playerActionRemaining,
        soundRadius, footRadius, soundPulseTime, footErrorTime[0],
        footErrorTime[1], orbit->GetYaw(), orbit->GetPitch()})
    w.F32(v);
  w.U8(paused);
  w.U8(aiEnabled);
  w.U8(lightsEnabled);
  auto r = traversal->CaptureNetwork();
  for (int v : {r.active, r.lastFoot, r.mistakeFoot, r.slips, r.floor})
    w.Put<std::int32_t>(v);
  for (float v : {r.progress, r.targetProgress, r.stamina, r.sinceFoot, r.speed,
                  r.stumbleTime})
    w.F32(v);
  w.U8(r.reverse);
  w.U8(r.mistake);
  WriteTransform(w, camera->GetGameObject()
                        ->GetComponent<TransformComponent>()
                        ->GetTransform());
  w.F32(camera->GetVerticalFovDegrees());
  return w.bytes;
}
bool BabyDollApplication::ApplyScenarioOnline(
    const std::vector<std::uint8_t> &bytes, std::uint64_t expectedHash) {
  NetReader r(bytes);
  bool valid = r.U32() == 5;
  PrototypeCheckpoint live, saved;
  auto a = ReadLongText(r, valid), b = ReadLongText(r, valid);
  if (!valid || !DecodePrototypeCheckpoint(a, live) ||
      !DecodePrototypeCheckpoint(b, saved) ||
      live.contentRevision != online->fingerprint)
    return false;
  LevelScenario state = *levelScenario;
  if (!state.Decode(live.scenarioState))
    return false;
  LevelScenario savedState = *levelScenario;
  if (!savedState.Decode(saved.scenarioState))
    return false;
  if (live.gameplay.size() != contentScene->gameplay.size() ||
      live.tables.size() != tables.size() ||
      live.props.size() != physicsProps.GetCount() ||
      saved.tables.size() != tables.size())
    return false;
  for (std::size_t i = 0; i < live.gameplay.size(); ++i)
    if (live.gameplay[i].id != contentScene->gameplay[i].item.id)
      return false;
  auto mode = r.U8();
  float speed = r.F32();
  bool stumbling = r.U8() != 0;
  int table = r.Get<std::int32_t>(), dead = r.Get<std::int32_t>();
  float values[12];
  for (float &v : values) {
    v = r.F32();
    valid = valid && std::isfinite(v) && std::abs(v) < 1e7f;
  }
  bool pause = r.U8() != 0, ai = r.U8() != 0, lights = r.U8() != 0;
  TraversalNetState route;
  for (int *p : {&route.active, &route.lastFoot, &route.mistakeFoot,
                 &route.slips, &route.floor})
    *p = r.Get<std::int32_t>();
  for (float *p : {&route.progress, &route.targetProgress, &route.stamina,
                   &route.sinceFoot, &route.speed, &route.stumbleTime}) {
    *p = r.F32();
    valid = valid && std::isfinite(*p);
  }
  route.reverse = r.U8() != 0;
  route.mistake = r.U8() != 0;
  Transform pose = ReadTransform(r);
  float fov = r.F32();
  float q =
      pose.rotation.x * pose.rotation.x + pose.rotation.y * pose.rotation.y +
      pose.rotation.z * pose.rotation.z + pose.rotation.w * pose.rotation.w;
  if (!valid || !r.Ok() || !r.AtEnd() ||
      mode > static_cast<int>(PlayerMode::Hanging) || !std::isfinite(speed) ||
      speed < 0 || speed > 5000 || dead < 0 || table < -1 ||
      table >= int(tables.size()) || route.active < -1 ||
      route.active >= int(traversal->links.size()) || route.floor < 0 ||
      route.floor >= int(config.floorHeights.size()) || route.progress < 0 ||
      route.progress > 1 || !std::isfinite(pose.position.Length()) ||
      !std::isfinite(q) || std::abs(q - 1) > .001f || !std::isfinite(fov) ||
      fov < 1 || fov > 179)
    return false;
  // No world mutation until all fields and authored identities have passed
  // validation.
  *levelScenario = std::move(state);
  SelectScenarioStitch(levelScenario->chapter);
  progress = live.progress;
  inventory->Restore(live.hands);
  RestoreContentGameplay(live.gameplay);
  for (std::size_t i = 0; i < tables.size(); ++i)
    tables[i]->Restore(live.tables[i]);
  physicsProps.Restore(*world, live.props);
  player->ApplyRemote(live.playerPosition, live.facingYaw,
                      static_cast<PlayerMode>(mode), speed, live.playerLastFoot,
                      stumbling);
  brain->Restore(live.monster);
  heart->Restore(live.heart);
  hearing->RestoreSequence(live.soundSequence);
  occupiedTable = table;
  deaths = dead;
  checkpoint = std::move(saved);
  traversal->ApplyNetwork(route);
  gameTime = values[0];
  clearTime = values[1];
  caughtTime = values[2];
  exitTime = values[3];
  playerActionRemaining = values[4];
  soundRadius = values[5];
  footRadius = values[6];
  soundPulseTime = values[7];
  footErrorTime = {values[8], values[9]};
  orbit->ApplyRemoteLook(values[10], values[11]);
  paused = pause;
  aiEnabled = ai;
  lightsEnabled = lights;
  monsterPlaced = levelScenario->visible;
  previousPlayerPosition = player->GetPosition();
  previousPlayerYaw = player->GetYaw();
  previousMonsterPosition = brain->GetPosition();
  previousMonsterYaw = brain->GetYaw();
  ApplyTableVisuals();
  StepContentGameplay(0);
  RefreshScenarioVisuals();
  online->remoteCamera = pose;
  online->remoteFov = fov;
  online->hasRemoteCamera = true;
  camera->GetGameObject()->GetComponent<TransformComponent>()->SetTransform(
      pose);
  camera->SetVerticalFovDegrees(fov);
  if (paused || !levelScenario->readID.empty())
    SetCaptured(false);
  return HashBytes(CaptureScenarioOnline()) == expectedHash;
}

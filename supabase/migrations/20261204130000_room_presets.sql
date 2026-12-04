-- Preset messages: each room keeps up to 8 short messages that the app writes to members' boards during
-- Connect. The default is the same six the firmware starts with (DEFAULT_PRESETS in firmware/src/main.cpp).
-- The board takes 1 to 8 lines of 1 to 26 printable ASCII characters; set_room_presets checks each one, so
-- the column only guards the count.
alter table public.rooms
  add column presets text[] not null
    default array['Waar ben je?', 'Kom naar mij', 'Wacht op mij', 'Alles goed', 'Bij de bar', 'Ga naar huis']
    check (cardinality(presets) between 1 and 8);

-- Members can't update rooms directly (no update policy), so any member edits the presets through here.
-- Members already on the room screen get a presets_changed broadcast and refetch, like members_changed.
create function public.set_room_presets(p_room_id uuid, p_presets text[])
returns void
language plpgsql
security definer
set search_path = ''
as $$
declare
  v_presets text[];
begin
  if (select auth.uid()) is null then
    raise exception 'Not signed in';
  end if;

  select array_agg(btrim(p) order by i) into v_presets
  from unnest(p_presets) with ordinality as t (p, i);

  if coalesce(cardinality(v_presets), 0) not between 1 and 8 then
    raise exception 'A group needs 1 to 8 quick messages';
  end if;
  if exists (select 1 from unnest(v_presets) as p where p is null or p !~ '^[\x20-\x7E]{1,26}$') then
    raise exception 'Each quick message must be 1 to 26 characters, without accents or emoji';
  end if;

  update public.rooms
  set presets = v_presets
  where id = p_room_id and private.is_room_member(id);

  if not found then
    raise exception 'You are not in this group';
  end if;

  perform realtime.send('{}'::jsonb, 'presets_changed', 'room:' || p_room_id::text, true);
end;
$$;

revoke execute on function public.set_room_presets(uuid, text[]) from public, anon;
grant execute on function public.set_room_presets(uuid, text[]) to authenticated;

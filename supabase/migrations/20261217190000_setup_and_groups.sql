-- Setup and groups: a group has at most 10 people, you're in one group at a time, members have a colour, a changed
-- name reaches the group, and a lost device shows in the group. See docs/decisions.md.
-- Error codes the app translates: VJ001 group full, VJ002 too many attempts, VJ003 not in this group.

alter table public.room_members
  add column color text check (color ~ '^#[0-9A-F]{6}$'),
  add column lost_at timestamptz;

-- Puts the caller in a room and takes them out of any other. Locks the room, so two people can't both take the
-- last place.
create function private.enter_room(p_room_id uuid, p_display_name text, p_color text)
returns void
language plpgsql
security definer
set search_path = ''
as $$
declare
  v_user uuid := (select auth.uid());
begin
  perform 1 from public.rooms where id = p_room_id for update;

  if (select count(*) from public.room_members where room_id = p_room_id and user_id <> v_user) >= 10 then
    raise exception 'This group is full' using errcode = 'VJ001';
  end if;

  delete from public.room_members where user_id = v_user and room_id <> p_room_id;

  insert into public.room_members (room_id, user_id, display_name, color)
  values (p_room_id, v_user, btrim(p_display_name), upper(p_color))
  on conflict (room_id, user_id) do update
    set display_name = excluded.display_name, color = coalesce(excluded.color, public.room_members.color);
end;
$$;

revoke execute on function private.enter_room(uuid, text, text) from public, anon, authenticated;

-- p_color has a default, so the website, which doesn't send it, keeps working.
drop function public.create_room(text, text);
create function public.create_room(p_name text, p_display_name text, p_color text default null)
returns public.rooms
language plpgsql
security definer
set search_path = ''
as $$
declare
  v_room public.rooms;
begin
  if (select auth.uid()) is null then
    raise exception 'Not signed in';
  end if;

  loop
    begin
      insert into public.rooms (name, pin, created_by)
      values (btrim(p_name), lpad(((('x' || encode(extensions.gen_random_bytes(4), 'hex'))::bit(32)::bigint) % 1000000)::text, 6, '0'), (select auth.uid()))
      returning * into v_room;
      exit;
    exception when unique_violation then
      -- Same name and PIN already taken: roll a new PIN.
    end;
  end loop;

  perform private.enter_room(v_room.id, p_display_name, p_color);
  return v_room;
end;
$$;

drop function public.join_room(text, text, text);
create function public.join_room(p_name text, p_pin text, p_display_name text, p_color text default null)
returns public.rooms
language plpgsql
security definer
set search_path = ''
as $$
declare
  v_room public.rooms;
begin
  if (select auth.uid()) is null then
    raise exception 'Not signed in';
  end if;

  -- One join per room name at a time, so parallel guesses can't all pass the count below.
  perform pg_advisory_xact_lock(hashtext(lower(btrim(p_name))));

  if (
    select count(*) from private.join_attempts
    where user_id = (select auth.uid()) and attempted_at > now() - interval '10 minutes'
  ) >= 10
  or (
    select count(*) from private.join_attempts
    where room_name = lower(btrim(p_name)) and attempted_at > now() - interval '10 minutes'
  ) >= 30 then
    raise exception 'Too many attempts. Try again in a few minutes.' using errcode = 'VJ002';
  end if;

  select * into v_room from public.rooms
  where lower(name) = lower(btrim(p_name)) and pin = btrim(p_pin);

  -- Return null instead of raising: an exception would roll back the attempt we just logged.
  if v_room.id is null then
    insert into private.join_attempts (user_id, room_name) values ((select auth.uid()), lower(btrim(p_name)));
    return null;
  end if;

  perform private.enter_room(v_room.id, p_display_name, p_color);
  return v_room;
end;
$$;

-- Members can't update room_members directly (no update policy), so their own name and colour go through here.
-- The update trigger on room_members tells the other members.
create function public.set_profile(p_room_id uuid, p_display_name text, p_color text)
returns void
language plpgsql
security definer
set search_path = ''
as $$
begin
  update public.room_members
  set display_name = btrim(p_display_name), color = upper(p_color)
  where room_id = p_room_id and user_id = (select auth.uid());

  if not found then
    raise exception 'You are not in this group' using errcode = 'VJ003';
  end if;
end;
$$;

-- Marks your own device as lost or found, for the member list in the app. The device itself locks over the radio.
create function public.set_lost(p_room_id uuid, p_lost boolean)
returns void
language plpgsql
security definer
set search_path = ''
as $$
begin
  update public.room_members
  set lost_at = case when p_lost then now() end
  where room_id = p_room_id and user_id = (select auth.uid());

  if not found then
    raise exception 'You are not in this group' using errcode = 'VJ003';
  end if;
end;
$$;

revoke execute on function public.create_room(text, text, text) from public, anon;
revoke execute on function public.join_room(text, text, text, text) from public, anon;
revoke execute on function public.set_profile(uuid, text, text) from public, anon;
revoke execute on function public.set_lost(uuid, boolean) from public, anon;
grant execute on function public.create_room(text, text, text) to authenticated;
grant execute on function public.join_room(text, text, text, text) to authenticated;
grant execute on function public.set_profile(uuid, text, text) to authenticated;
grant execute on function public.set_lost(uuid, boolean) to authenticated;

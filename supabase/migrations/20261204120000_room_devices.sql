-- Boards: each room gets its own radio group (4-byte ID, 16-byte AES key) that the app writes to members' boards
-- over Bluetooth, and each member can record which board they set up. The group lives on rooms, so the
-- "Members can see their rooms" policy keeps it away from non-members.

-- New projects don't grant table access to the API roles by default, and the app reads rooms and members (and
-- leaves rooms) directly. RLS still limits every row to members; there are no insert or update policies.
grant select on public.rooms to authenticated;
grant select, delete on public.room_members to authenticated;

create function private.new_group_id()
returns text
language plpgsql
volatile
set search_path = ''
as $$
declare
  v_id text;
begin
  loop
    v_id := upper(encode(extensions.gen_random_bytes(4), 'hex'));
    -- DE300001 is the public demo group every board starts in.
    exit when v_id <> 'DE300001' and not exists (select 1 from public.rooms where group_id = v_id);
  end loop;
  return v_id;
end;
$$;

revoke execute on function private.new_group_id() from public, anon, authenticated;

alter table public.rooms
  add column group_id text check (group_id ~ '^[0-9A-F]{8}$' and group_id <> 'DE300001'),
  add column group_key text check (group_key ~ '^[0-9a-f]{32}$');

update public.rooms
set group_id = private.new_group_id(), group_key = encode(extensions.gen_random_bytes(16), 'hex');

-- Defaults fill in rooms made by create_room. A clash on group_id is a unique_violation, which create_room
-- already retries with fresh defaults.
alter table public.rooms
  alter column group_id set default private.new_group_id(),
  alter column group_id set not null,
  alter column group_key set default encode(extensions.gen_random_bytes(16), 'hex'),
  alter column group_key set not null;

create unique index rooms_group_id_key on public.rooms (group_id);

-- The board's ID as it advertises it (Buddy-<ID>): 4 hex characters, uppercase.
alter table public.room_members
  add column device_id text check (device_id ~ '^[0-9A-F]{4}$');

-- Members can't update room_members directly (no update policy), so their own board goes through here.
create function public.set_device_id(p_room_id uuid, p_device_id text)
returns void
language plpgsql
security definer
set search_path = ''
as $$
begin
  if (select auth.uid()) is null then
    raise exception 'Not signed in';
  end if;
  if p_device_id is not null and p_device_id !~ '^[0-9A-Fa-f]{4}$' then
    raise exception 'Board ID must be 4 hex characters';
  end if;

  update public.room_members
  set device_id = upper(p_device_id)
  where room_id = p_room_id and user_id = (select auth.uid());

  if not found then
    raise exception 'You are not in this group';
  end if;
end;
$$;

revoke execute on function public.set_device_id(uuid, text) from public, anon;
grant execute on function public.set_device_id(uuid, text) to authenticated;

-- Run with: supabase test db
begin;
select plan(9);

insert into auth.users (id, email) values
  ('00000000-0000-0000-0000-00000000000a', 'a@test.local'),
  ('00000000-0000-0000-0000-00000000000b', 'b@test.local');

set local role authenticated;
set local request.jwt.claims = '{"sub": "00000000-0000-0000-0000-00000000000a", "role": "authenticated"}';

create temp table made on commit drop as select * from public.create_room('Key test', 'Anna');
grant select on made to authenticated;

select ok((select group_id ~ '^[0-9A-F]{8}$' and group_id <> 'DE300001' from made), 'create_room gives a random group ID');
select ok((select group_key ~ '^[0-9a-f]{32}$' from made), 'create_room gives a 16-byte key');
select is((select group_key from public.rooms where id = (select id from made)), (select group_key from made),
  'a member can read the key');

select lives_ok($$ select public.set_device_id((select id from made), 'ab12') $$, 'a member sets their board');
select is((select device_id from public.room_members where room_id = (select id from made)), 'AB12',
  'the board ID is stored uppercase');
select throws_ok($$ select public.set_device_id((select id from made), 'xyz') $$, 'P0001',
  'Board ID must be 4 hex characters', 'a bad board ID is refused');
select is_empty($$ update public.room_members set device_id = 'CD34' returning 1 $$,
  'members cannot update their row directly');

set local request.jwt.claims = '{"sub": "00000000-0000-0000-0000-00000000000b", "role": "authenticated"}';

select is_empty($$ select group_key from public.rooms where id = (select id from made) $$,
  'a non-member cannot read the key');
select throws_ok($$ select public.set_device_id((select id from made), 'CD34') $$, 'P0001',
  'You are not in this group', 'a non-member cannot set a board in the room');

select * from finish();
rollback;

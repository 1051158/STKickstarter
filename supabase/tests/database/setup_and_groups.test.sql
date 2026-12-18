-- Run with: supabase test db
begin;
select plan(16);

insert into auth.users (id, email)
select ('00000000-0000-0000-0000-0000000000' || lpad(i::text, 2, '0'))::uuid, 'u' || i || '@test.local'
from generate_series(1, 12) as i;

create function pg_temp.as_user(i int) returns void language sql as $$
  select set_config('request.jwt.claims',
    json_build_object('sub', '00000000-0000-0000-0000-0000000000' || lpad(i::text, 2, '0'), 'role', 'authenticated')::text, true);
$$;

select pg_temp.as_user(1);
set local role authenticated;

create temp table made on commit drop as select * from public.create_room('Vol', 'Anna', '#7c6ce8');
select is((select color from public.room_members where room_id = (select id from made)), '#7C6CE8',
  'the colour is stored in capitals');

-- people 2 to 10 join
do $$
begin
  for i in 2..10 loop
    perform pg_temp.as_user(i);
    perform public.join_room('vol', (select pin from made), 'Persoon ' || i);
  end loop;
end;
$$;
select is((select count(*)::int from public.room_members where room_id = (select id from made)), 10, 'ten people fit');

select pg_temp.as_user(11);
select throws_ok($$ select public.join_room('Vol', (select pin from made), 'Elf') $$, 'VJ001', 'This group is full',
  'the eleventh is refused');

select pg_temp.as_user(10);
select lives_ok($$ select public.join_room('Vol', (select pin from made), 'Tien opnieuw') $$,
  'a member of a full group can join again');
select is((select display_name from public.room_members where user_id = auth.uid()), 'Tien opnieuw',
  'joining again updates the name');

-- one group at a time
create temp table other on commit drop as select * from public.create_room('Ander', 'Tien');
select is((select array_agg(room_id) from public.room_members where user_id = auth.uid()),
  array[(select id from other)], 'a new group takes you out of the old one');

select pg_temp.as_user(11);
select lives_ok($$ select public.join_room('Vol', (select pin from made), 'Elf', '#112233') $$,
  'the free place can be taken');

-- a wrong PIN keeps you where you are
select is((select id from public.join_room('Ander', 'x', 'Elf')), null, 'a wrong PIN gives nothing');
select is((select count(*)::int from public.room_members where user_id = auth.uid()), 1, 'and you stay in your group');

-- profile
select lives_ok($$ select public.set_profile((select id from made), ' Elfje ', '#aabbcc') $$, 'a member changes their profile');
select is((select display_name || color from public.room_members where user_id = auth.uid()), 'Elfje#AABBCC',
  'the group sees the new name and colour');
select throws_ok($$ select public.set_profile((select id from other), 'Elfje', '#AABBCC') $$, 'VJ003',
  'You are not in this group', 'not in a group you are not in');

-- lost and found
select lives_ok($$ select public.set_lost((select id from made), true) $$, 'a member marks their device as lost');
select pg_temp.as_user(1);
select is((select count(*)::int from public.room_members where room_id = (select id from made) and lost_at is not null), 1,
  'the others see that one device is lost');
select pg_temp.as_user(11);
select public.set_lost((select id from made), false);
select is((select lost_at from public.room_members where user_id = auth.uid()), null, 'and found again');

select pg_temp.as_user(12);
select throws_ok($$ select public.set_lost((select id from made), true) $$, 'VJ003', 'You are not in this group',
  'a non-member cannot mark anything');

select * from finish();
rollback;

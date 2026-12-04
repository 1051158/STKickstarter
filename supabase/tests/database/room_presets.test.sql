-- Run with: supabase test db
begin;
select plan(10);

insert into auth.users (id, email) values
  ('00000000-0000-0000-0000-00000000000a', 'a@test.local'),
  ('00000000-0000-0000-0000-00000000000b', 'b@test.local');

set local role authenticated;
set local request.jwt.claims = '{"sub": "00000000-0000-0000-0000-00000000000a", "role": "authenticated"}';

create temp table made on commit drop as select * from public.create_room('Preset test', 'Anna');
grant select on made to authenticated;

select is((select presets from public.rooms where id = (select id from made)),
  array['Waar ben je?', 'Kom naar mij', 'Wacht op mij', 'Alles goed', 'Bij de bar', 'Ga naar huis'],
  'a new room gets the six default presets');

select lives_ok($$ select public.set_room_presets((select id from made), array['  Hoi  ', 'Ik ben er']) $$,
  'a member sets the presets');
select is((select presets from public.rooms where id = (select id from made)), array['Hoi', 'Ik ben er'],
  'the presets are stored trimmed');

select throws_ok($$ select public.set_room_presets((select id from made), array['1','2','3','4','5','6','7','8','9']) $$,
  'P0001', 'A group needs 1 to 8 quick messages', 'nine presets are refused');
select throws_ok($$ select public.set_room_presets((select id from made), array[]::text[]) $$,
  'P0001', 'A group needs 1 to 8 quick messages', 'an empty list is refused');
select throws_ok($$ select public.set_room_presets((select id from made), array[repeat('a', 27)]) $$,
  'P0001', 'Each quick message must be 1 to 26 characters, without accents or emoji', 'a 27-character preset is refused');
select throws_ok($$ select public.set_room_presets((select id from made), array['Café']) $$,
  'P0001', 'Each quick message must be 1 to 26 characters, without accents or emoji', 'a non-ASCII preset is refused');

select is_empty($$ update public.rooms set presets = array['Direct'] returning 1 $$,
  'members cannot update the presets directly');
select is((select presets from public.rooms where id = (select id from made)), array['Hoi', 'Ik ben er'],
  'the presets are unchanged after a direct update');

set local request.jwt.claims = '{"sub": "00000000-0000-0000-0000-00000000000b", "role": "authenticated"}';

select throws_ok($$ select public.set_room_presets((select id from made), array['Hallo']) $$, 'P0001',
  'You are not in this group', 'a non-member cannot set the presets');

select * from finish();
rollback;

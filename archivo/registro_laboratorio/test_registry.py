from concurrent.futures import ThreadPoolExecutor
from tempfile import TemporaryDirectory
from unittest import TestCase, main
from registry import register, identity, uuid, sqlite3, Path


class RegistryTests(TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name)
        self.path = self.folder / "registry.sqlite3"

    def test_restart(self):
        first = register(self.path, identity(self.folder))
        self.assertEqual(first, register(self.path, identity(self.folder)))

    def test_collision(self):
        a = register(self.path, uuid.uuid4(), lambda: 111111111)
        b = register(self.path, uuid.uuid4(), iter([a, 222222222]).__next__)
        self.assertEqual(b, 222222222)

    def test_concurrent(self):
        keys = [uuid.uuid4() for _ in range(100)]
        with ThreadPoolExecutor(12) as pool:
            codes = list(pool.map(lambda k: register(self.path, k), keys * 3))
        self.assertEqual(len(set(codes)), 100)
        self.assertEqual(codes[:100] * 3, codes)

    def test_retired(self):
        key = uuid.uuid4()
        old = register(self.path, key)
        with sqlite3.connect(self.path) as db:
            db.execute("UPDATE devices SET disabled=1")
            for sql in ["DELETE FROM devices", "UPDATE devices SET code=333333333"]:
                with self.assertRaises(sqlite3.IntegrityError):
                    db.execute(sql)
        db.close()
        with self.assertRaises(PermissionError):
            register(self.path, key)
        self.assertNotEqual(old, register(self.path, uuid.uuid4(), iter([old,444444444]).__next__))


if __name__ == "__main__":
    main()

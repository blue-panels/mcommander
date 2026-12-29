# S3 Plugin <!-- help:notitle -->

S3 object storage plugin

Navigation:

```
  Connection list -> Bucket list -> Object browser

  Enter      - open connection / enter bucket / enter directory
  Backspace  - go up (directory -> bucket -> connections)
```

File operations:

```
  F3         - download the selected file to a temporary file and view it
  Shift-F3   - show metadata for the selected file
  F5         - copy file(s) to local panel
  F6         - move file(s) to local panel
  F7         - create bucket (at bucket level) or directory prefix
  F8         - delete selected file(s) or bucket
  Shift-F5   - upload file(s) from local panel
  Shift-F6   - upload and remove local file(s)
```

Connection management:

```
  F4         - edit selected connection
  F7         - create new connection (at connection level)
  F8         - delete selected connection
```

Config file: ~/.config/mc6/s3-connections.ini

Downloads time out after 30 seconds of stalled transfer by default. The
connection's `timeout` setting overrides this interval in seconds.

# S3 Connection <!-- help:notitle -->

S3 Connection settings

```
  Connection name   - display label for the connection list

  Access Key        - S3 access key ID

  Secret Key        - S3 secret access key (stored encoded in config)

  Region            - AWS region, e.g. us-east-1, eu-west-1
                      Default: us-east-1

  Endpoint URL      - custom S3-compatible endpoint URL
                      Required for MinIO, Ceph, Cloudflare R2, etc.
                      Leave empty for Amazon AWS.
                      Example: https://ACCOUNT_ID.r2.cloudflarestorage.com

  Buckets           - comma-separated list of bucket names
                      When set, the plugin uses this list instead of
                      querying the server for available buckets.
                      Use this when your provider does not support
                      the ListBuckets API (e.g. Cloudflare R2).
                      Example: my-bucket,other-bucket

  Path-style URLs   - use path-style URLs (endpoint/bucket/key)
                      instead of virtual-hosted (bucket.endpoint/key).
                      Required for some MinIO/Ceph setups.
```
